#include "game/online_view.h"

#include "game/hud.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <glm/common.hpp>
#include <glm/matrix.hpp>

namespace circuit::game {
namespace {

constexpr TextColor kGlass{0.05F, 0.06F, 0.07F, 0.62F};
constexpr TextColor kText{0.92F, 0.95F, 0.96F, 1.0F};
constexpr TextColor kFaint{0.62F, 0.69F, 0.73F, 1.0F};
constexpr TextColor kOwn{1.0F, 0.86F, 0.45F, 1.0F};
constexpr double kMetresPerMile = 1852.0;

std::string upper(std::string_view text) {
    std::string result(text);
    std::ranges::transform(result, result.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return result;
}

UiPanel panel_at(glm::vec2 left_top, glm::vec2 size) {
    UiPanel panel;
    panel.left_top_px = glm::ivec2(glm::floor(left_top));
    panel.size_px = glm::uvec2(glm::max(glm::ceil(size), glm::vec2(1.0F)));
    panel.fill({0.0F, 0.0F}, glm::vec2(panel.size_px), kGlass);
    return panel;
}

UiPanel describe_tag(const NameTag& tag, float capital) {
    const float size = 0.72F * capital;
    const glm::vec2 room(text_width_px(tag.text, size) + capital, 1.5F * capital);
    // Above the aircraft, whose middle is the point.
    UiPanel panel = panel_at(tag.at_px - glm::vec2(room.x / 2.0F, 3.2F * capital), room);
    panel.text({0.5F * capital, 0.4F * capital}, size, tag.text, team_color(tag.team));
    return panel;
}

UiPanel describe_news(const OnlineOverlay& overlay, glm::uvec2 window_px, float capital) {
    const float size = 0.8F * capital;
    const float width = std::floor(static_cast<float>(window_px.x) * 0.36F);
    struct Line {
        std::string text;
        TextColor color;
    };
    std::vector<Line> lines;
    for (const Multiplayer::News& each : overlay.news) {
        const TextColor color =
            each.kind == net::Event::Kind::kToAll || each.kind == net::Event::Kind::kToTeam
                ? team_color(each.team)
                : kFaint;
        for (std::string& text : wrapped(each.text, size, width - 1.6F * capital)) {
            lines.push_back({std::move(text), color});
        }
    }
    if (overlay.typed) {
        const std::string line =
            std::format("{} {}_", overlay.to_team ? "To the team:" : "To all:", *overlay.typed);
        for (std::string& text : wrapped(line, size, width - 1.6F * capital)) {
            lines.push_back({std::move(text), kText});
        }
    }
    constexpr std::size_t kMostLines = 9;
    if (lines.size() > kMostLines) {
        lines.erase(lines.begin(), lines.end() - static_cast<std::ptrdiff_t>(kMostLines));
    }
    if (lines.empty()) {
        return {};
    }
    const float height = (0.8F + 1.5F * static_cast<float>(lines.size())) * capital;
    // It grows upwards from the middle, clear of the displays and, on the left, of the map.
    UiPanel panel = panel_at({static_cast<float>(window_px.x) - width - capital,
                              std::max(static_cast<float>(window_px.y) * 0.52F - height, 0.0F)},
                             {width, height});
    float top = 0.7F * capital;
    for (const Line& line : lines) {
        panel.text({0.8F * capital, top}, size, line.text, line.color);
        top += 1.5F * capital;
    }
    return panel;
}

UiPanel describe_roster(const OnlineOverlay& overlay, glm::uvec2 window_px, float capital) {
    std::ptrdiff_t rows = 1;
    for (const net::Team team : {net::Team::kBlue, net::Team::kRed}) {
        rows = std::max(rows, std::ranges::count_if(overlay.roster.players, [team](const auto& each) {
                            return each.profile.team == team;
                        }));
    }
    const glm::vec2 window(window_px);
    const glm::vec2 size(std::min(56.0F * capital, 0.94F * window.x),
                         (3.6F + 1.7F * static_cast<float>(rows)) * capital);
    UiPanel panel = panel_at({(window.x - size.x) / 2.0F, 0.2F * window.y}, size);
    describe_teams(panel, overlay.roster, overlay.own_id, 0.9F * capital, 0.9F * capital);
    return panel;
}

} // namespace

OnlineView online_view(Multiplayer& multiplayer) {
    OnlineView view;
    view.active = multiplayer.active();
    view.joined = multiplayer.joined();
    view.trouble = multiplayer.trouble();
    view.status = multiplayer.status();
    view.code = multiplayer.code();
    if (const auto router = multiplayer.router()) {
        switch (*router) {
        case net::PortMapping::State::kAsking:
            view.reach = "Asking your router to let friends in from the internet. Wait before you copy";
            break;
        case net::PortMapping::State::kOpen:
            view.reach = "It works from anywhere on the internet";
            break;
        case net::PortMapping::State::kRefused:
            view.reach =
                "It works in this network only. Your router did not open a port for the internet. The "
                "README says how to do it by hand";
            break;
        }
    }
    if (const net::Client* const client = multiplayer.client()) {
        view.leads = client->roster().players.empty() || client->leads();
        view.own_id = client->id();
        view.roster = client->roster();
        view.news = multiplayer.news();
    }
    for (const auto& game : multiplayer.nearby()) {
        view.nearby.push_back(std::format("{}  {} {}", game.beacon.name, game.beacon.players,
                                          game.beacon.players == 1 ? "PILOT" : "PILOTS"));
    }
    return view;
}

TextColor team_color(net::Team team) {
    return team == net::Team::kBlue ? TextColor{0.50F, 0.78F, 1.0F, 1.0F}
                                    : TextColor{1.0F, 0.52F, 0.46F, 1.0F};
}

std::optional<glm::vec2> in_window(const glm::dvec3& render_position_m, const rendering::CameraView& camera,
                                   glm::uvec2 window_px) {
    const glm::dvec4 eye = glm::inverse(camera.render_from_camera) * glm::dvec4(render_position_m, 1.0);
    if (eye.z >= -camera.near_m) {
        return std::nullopt;
    }
    const glm::dvec2 window(window_px);
    const double scale = 0.5 * window.y / (-eye.z * std::tan(camera.vertical_fov_rad / 2.0));
    const glm::dvec2 at = window * 0.5 + glm::dvec2(eye.x, -eye.y) * scale;
    if (at.x < 0.0 || at.y < 0.0 || at.x >= window.x || at.y >= window.y) {
        return std::nullopt;
    }
    return glm::vec2(at);
}

std::string tag_text(const OtherPilot& pilot, std::string_view aircraft, double distance_m) {
    return distance_m < kMetresPerMile
               ? std::format("{}  {}  {:.0f} M", pilot.name, aircraft, std::round(distance_m / 10.0) * 10.0)
               : std::format("{}  {}  {:.1f} NM", pilot.name, aircraft, distance_m / kMetresPerMile);
}

std::vector<UiPanel> online_panels(const OnlineOverlay& overlay, glm::uvec2 window_px) {
    const float capital = hud_capital_px(window_px);
    std::vector<UiPanel> panels(kOnlinePanels);
    constexpr std::size_t kTags = net::kMaxPlayers - 1;
    for (std::size_t i = 0; i < std::min(overlay.tags.size(), kTags); ++i) {
        panels[i] = describe_tag(overlay.tags[i], capital);
    }
    panels[kTags] = describe_news(overlay, window_px, capital);
    if (overlay.show_roster) {
        panels[kTags + 1] = describe_roster(overlay, window_px, capital);
    }
    return panels;
}

float describe_teams(UiPanel& panel, const net::Roster& roster, std::uint16_t own_id, float top,
                     float capital) {
    float bottom = top;
    const float half = static_cast<float>(panel.size_px.x) / 2.0F;
    for (const net::Team team : {net::Team::kBlue, net::Team::kRed}) {
        const float left = (team == net::Team::kBlue ? 0.0F : half) + capital;
        const float right = left + half - 2.0F * capital;
        panel.text({left, top}, capital, team == net::Team::kBlue ? "BLUE FORCE" : "RED FORCE",
                   team_color(team));
        panel.text_right({right, top + 0.2F * capital}, 0.7F * capital, "BEST LANDING", kFaint);
        float row = top + 2.1F * capital;
        for (const net::RosterEntry& each : roster.players) {
            if (each.profile.team != team) {
                continue;
            }
            const float room = 0.48F * (right - left);
            const float size = 0.85F * capital *
                               std::min(1.0F, room / text_width_px(each.profile.name + " ", 0.85F * capital));
            panel.text({left, row}, size, each.profile.name, each.id == own_id ? kOwn : kText);
            panel.text({left + 0.50F * (right - left), row + 0.1F * capital}, 0.7F * capital,
                       std::format("{} {}", upper(each.profile.aircraft), each.profile.airport), kFaint);
            panel.text_right({right, row}, 0.85F * capital,
                             each.best_score > 0 ? std::to_string(each.best_score) : "-", kText);
            row += 1.85F * capital;
        }
        bottom = std::max(bottom, row);
    }
    return bottom;
}

} // namespace circuit::game

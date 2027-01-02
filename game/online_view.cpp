#include "game/online_view.h"

#include "game/hud.h"
#include "game/theme.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <glm/common.hpp>
#include <glm/matrix.hpp>

namespace circuit::game {
namespace {

using namespace theme;

constexpr double kMetresPerMile = 1852.0;

std::string upper(std::string_view text) {
    std::string result(text);
    std::ranges::transform(result, result.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return result;
}

UiPanel panel_at(glm::vec2 left_top, glm::vec2 size, float corner) {
    UiPanel panel;
    panel.left_top_px = glm::ivec2(glm::floor(left_top));
    panel.size_px = glm::uvec2(glm::max(glm::ceil(size), glm::vec2(1.0F)));
    panel.fill_round({0.0F, 0.0F}, glm::vec2(panel.size_px), corner, kOverlay);
    return panel;
}

UiPanel describe_tag(const NameTag& tag, float capital) {
    const float size = 0.8F * capital;
    const glm::vec2 room(print_width_px(tag.text, size) + capital, 1.6F * capital);
    // Above the aircraft, whose middle is the point.
    UiPanel panel = panel_at(tag.at_px - glm::vec2(room.x / 2.0F, 3.2F * capital), room, 0.3F * capital);
    panel.text({0.5F * capital, 0.4F * capital}, size, tag.text, team_color(tag.team));
    return panel;
}

UiPanel describe_news(const OnlineOverlay& overlay, glm::uvec2 window_px, float capital) {
    const float size = 0.9F * capital;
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
                : kQuiet;
        for (std::string& text : wrapped_print(each.text, size, width - 1.6F * capital)) {
            lines.push_back({std::move(text), color});
        }
    }
    if (overlay.typed) {
        const std::string line =
            std::format("{} {}|", overlay.to_team ? "To the team:" : "To all:", *overlay.typed);
        for (std::string& text : wrapped_print(line, size, width - 1.6F * capital)) {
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
    float widest = 0.0F;
    for (const Line& line : lines) {
        widest = std::max(widest, print_width_px(line.text, size));
    }
    const float needed = std::min(width, widest + 1.6F * capital); // No more, so that it hides little.
    // It grows upwards from the middle, clear of the displays and, on the left, of the map.
    UiPanel panel = panel_at({static_cast<float>(window_px.x) - needed - capital,
                              std::max(static_cast<float>(window_px.y) * 0.52F - height, 0.0F)},
                             {needed, height}, 0.4F * capital);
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
                         (4.0F + 1.85F * static_cast<float>(rows)) * capital);
    UiPanel panel = panel_at({(window.x - size.x) / 2.0F, 0.2F * window.y}, size, 0.4F * capital);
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
                                          game.beacon.players == 1 ? "pilot" : "pilots"));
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
    if (const auto& radio = overlay.radio) {
        panels[kTags + 2] = radio_panel(*radio, overlay.roster, overlay.own_id, window_px);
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
        const TextColor color = team_color(team);
        panel.text({left, top}, capital, team == net::Team::kBlue ? "Blue team" : "Red team", color,
                   Weight::kStrong);
        panel.text_right({right, top + 0.15F * capital}, 0.8F * capital, "Best landing", kQuiet);
        const float line = std::round(top + 1.5F * capital);
        panel.fill({left, line}, {right, line + std::max(1.0F, std::round(0.12F * capital))}, color);
        float row = top + 2.4F * capital;
        for (const net::RosterEntry& each : roster.players) {
            if (each.profile.team != team) {
                continue;
            }
            const float room = 0.48F * (right - left);
            const float size =
                0.95F * capital *
                std::min(1.0F, room / print_width_px(each.profile.name + " ", 0.95F * capital));
            panel.text({left, row}, size, each.profile.name, kText,
                       each.id == own_id ? Weight::kStrong : Weight::kRegular);
            if (each.id == own_id) {
                panel.fill_round({left - 0.55F * capital, row}, {left - 0.3F * capital, row + size},
                                 0.12F * capital, kText);
            }
            panel.text({left + 0.50F * (right - left), row + 0.1F * capital}, 0.82F * capital,
                       std::format("{} {}", upper(each.profile.aircraft), each.profile.airport), kQuiet);
            panel.text_right({right, row}, 0.95F * capital,
                             each.best_score > 0 ? std::to_string(each.best_score) : "-", kText);
            row += 1.85F * capital;
        }
        bottom = std::max(bottom, row);
    }
    return bottom;
}

} // namespace circuit::game

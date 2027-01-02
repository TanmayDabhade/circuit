#include "game/radar_circle.h"

#include "game/chart.h"
#include "game/hud.h"
#include "game/online_view.h"
#include "game/text_canvas.h"
#include "game/theme.h"

#include <array>
#include <cmath>
#include <format>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <string_view>

namespace circuit::game {
namespace {

using namespace theme;

// In heights of a capital.
constexpr float kRose = 7.2F;
constexpr float kSide = 2.0F * 8.0F;
constexpr float kTop = 1.3F; ///< For the heading.
constexpr float kLines = 3.9F;

constexpr double kKmPerNauticalMile = 1.852;
constexpr TextColor kCourse{1.0F, 0.42F, 0.90F, 1.0F};
constexpr TextColor kAirfield{0.72F, 0.78F, 0.84F, 0.95F};

glm::vec2 on_circle(float radius, double angle_rad) {
    return radius * glm::vec2(std::sin(angle_rad), -std::cos(angle_rad));
}

TextColor color_of(Side side) {
    switch (side) {
    case Side::kBlue:
        return team_color(net::Team::kBlue);
    case Side::kRed:
        return team_color(net::Team::kRed);
    case Side::kNeutral:
        break;
    }
    return kAirfield;
}

glm::vec2 middle_px(float capital) {
    return capital * glm::vec2(kSide / 2.0F, kTop + kSide / 2.0F);
}

long compass(double angle_rad) {
    const long degrees = std::lround(glm::degrees(angle_rad)) % 360;
    return degrees <= 0 ? degrees + 360 : degrees;
}

} // namespace

double next_radar_range(double range_nm) {
    constexpr std::array<double, 6> kRanges{5.0, 10.0, 20.0, 40.0, 80.0, 0.0};
    for (std::size_t i = 0; i < kRanges.size(); ++i) {
        if (kRanges.at(i) == range_nm) {
            return kRanges.at((i + 1) % kRanges.size());
        }
    }
    return kRanges.front();
}

glm::vec2 radar_px(const RadarCircle& radar, const world::MapPositionKm& position_km, glm::uvec2 window_px) {
    const float capital = hud_capital_px(window_px);
    const glm::dvec2 way = position_km - radar.own.position_km;
    const double range = glm::length(way) / kKmPerNauticalMile / radar.range_nm;
    return middle_px(capital) + on_circle(static_cast<float>(range) * kRose * capital,
                                          std::atan2(way.x, -way.y) - radar.own.heading_rad);
}

glm::vec2 radar_size_px(glm::uvec2 window_px) {
    return glm::ceil(hud_capital_px(window_px) * glm::vec2(kSide, kTop + kSide + kLines));
}

core::Image radar_glass(glm::uvec2 window_px) {
    const float capital = hud_capital_px(window_px);
    TextCanvas canvas{glm::uvec2(radar_size_px(window_px))};
    const glm::vec2 middle = middle_px(capital);
    const float rose = kRose * capital;
    canvas.disc(middle, kSide / 2.0F * capital, kOverlay);
    canvas.circle(middle, rose, 0.10F * capital, kQuiet);
    canvas.circle(middle, rose / 2.0F, 0.06F * capital, {kQuiet.r, kQuiet.g, kQuiet.b, 0.55F});
    const glm::vec2 top(middle.x, kTop * capital);
    canvas.fill_round(top + glm::vec2(-1.7F, -1.25F) * capital, top + glm::vec2(1.7F, 0.55F) * capital,
                      0.3F * capital, kGlass);
    const float below = (kTop + kSide + 0.35F) * capital;
    canvas.fill_round({0.0F, below}, {kSide * capital, below + 3.5F * capital}, 0.4F * capital, kOverlay);
    return canvas.image();
}

core::Image radar_image(const RadarCircle& radar, const core::Image& glass, glm::uvec2 window_px) {
    const float capital = hud_capital_px(window_px);
    const double heading = radar.own.heading_rad;
    TextCanvas canvas = TextCanvas::on(glass);
    const glm::vec2 middle = middle_px(capital);
    const float rose = kRose * capital;
    const auto text = [&](glm::vec2 at, float size, std::string_view words, const TextColor& color) {
        const float px = size * capital;
        canvas.print(at - glm::vec2(print_width_px(words, px), px) / 2.0F, px, words, color);
    };
    constexpr std::array<std::string_view, 4> kNames{"N", "E", "S", "W"};
    for (int i = 0; i < 36; ++i) {
        const double angle = glm::radians(10.0 * i) - heading;
        const float in = (i % 3 == 0 ? 0.55F : 0.3F) * capital;
        canvas.line(middle + on_circle(rose, angle), middle + on_circle(rose - in, angle), 0.10F * capital,
                    kText);
        if (i % 9 == 0) {
            text(middle + on_circle(rose - 1.15F * capital, angle), 0.8F,
                 kNames.at(static_cast<std::size_t>(i / 9)), i == 0 ? kAmber : kText);
        }
    }
    const auto local = [&](const world::MapPositionKm& position) {
        return radar_px(radar, position, window_px) - middle;
    };

    if (radar.route != nullptr) {
        const Route& route = radar.route->route();
        glm::vec2 from(0.0F);
        for (std::size_t i = radar.route->next(); i < route.points.size(); ++i) {
            const glm::vec2 to = local(route.points[i].position_km);
            if (const auto shown = inside_circle(from, to, rose)) {
                canvas.line(middle + shown->first, middle + shown->second,
                            (i == radar.route->next() ? 0.22F : 0.12F) * capital, kCourse);
            }
            if (glm::length(to) < rose) {
                canvas.disc(middle + to, 0.22F * capital, kCourse);
            }
            from = to;
        }
    }
    for (const world::Airfield& airfield : radar.airfields) {
        const glm::vec2 at = local(airfield.centre_km);
        if (glm::length(at) > rose - 0.4F * capital) {
            continue;
        }
        canvas.circle(middle + at, 0.32F * capital, 0.10F * capital, kAirfield);
        const glm::vec2 along = on_circle(0.55F * capital, airfield.heading_rad - heading);
        canvas.line(middle + at - along, middle + at + along, 0.12F * capital, kAirfield);
        if (glm::length(at) > 2.0F * capital) { // Nearer, the own aircraft would cover the name.
            text(middle + at + glm::vec2(0.0F, 1.0F * capital), 0.55F, airfield.ident, kAirfield);
        }
    }
    for (const MapContact& contact : radar.contacts) {
        glm::vec2 at = local(contact.position_km);
        const TextColor color = color_of(contact.side);
        const float away = glm::length(at);
        if (away > rose) { // Out of range: only the direction.
            if (!contact.ship) {
                at *= (rose + 0.35F * capital) / away;
                canvas.disc(middle + at, 0.24F * capital, color);
            }
            continue;
        }
        if (contact.ship) {
            canvas.circle(middle + at, 0.3F * capital, 0.12F * capital, color);
        } else {
            std::array<glm::vec2, 3> corners{};
            for (std::size_t i = 0; i < corners.size(); ++i) {
                constexpr std::array<double, 3> kAngles{0.0, 145.0, 215.0};
                corners.at(i) = middle + at +
                                on_circle((i == 0 ? 0.6F : 0.5F) * capital,
                                          contact.heading_rad - heading + glm::radians(kAngles.at(i)));
            }
            canvas.polygon(corners, color);
        }
        text(middle + at + glm::vec2(0.0F, -1.0F * capital), 0.6F, contact.callsign, color);
    }
    // This aircraft.
    canvas.line(middle + glm::vec2(0.0F, -0.6F * capital), middle + glm::vec2(0.0F, 0.6F * capital),
                0.16F * capital, kText);
    canvas.line(middle + glm::vec2(-0.6F * capital, 0.0F), middle + glm::vec2(0.6F * capital, 0.0F),
                0.16F * capital, kText);
    canvas.line(middle + glm::vec2(-0.25F, 0.5F) * capital, middle + glm::vec2(0.25F, 0.5F) * capital,
                0.14F * capital, kText);

    const glm::vec2 top(middle.x, kTop * capital);
    text(top - glm::vec2(0.0F, 0.35F * capital), 1.0F, std::format("{:03}", compass(heading)), kText);
    text({(kSide - 1.3F) * capital, top.y + 0.6F * capital}, 0.6F, std::format("{:.0f} NM", radar.range_nm),
         kText);

    const float below = (kTop + kSide + 0.35F) * capital;
    const auto row = [&](float y, const std::string& left, const std::string& right, const TextColor& color) {
        const float size = 0.85F * capital;
        canvas.print({0.5F * capital, y}, size, left, color);
        canvas.print({(kSide - 0.5F) * capital - print_width_px(right, size), y}, size, right, color);
    };
    row(below + 0.55F * capital, std::format("{} kt", std::lround(radar.own.ground_speed_kt)),
        std::format("{} ft", std::lround(radar.own.altitude_ft)), kText);
    if (radar.route != nullptr) {
        const RoutePoint& next = radar.route->route().points[radar.route->next()];
        const BearingRange way = bearing_range(radar.own.position_km, next.position_km);
        row(below + 2.05F * capital, std::string(next.name),
            std::format("{:03}  {:.1f} NM", compass(glm::radians(way.bearing_deg)), way.range_nm), kCourse);
    } else {
        row(below + 2.05F * capital, std::format("{}: map", radar.map_key),
            std::format("{}: range", radar.range_key), kQuiet);
    }
    return canvas.image();
}

} // namespace circuit::game

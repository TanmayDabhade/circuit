#include "game/glass_pen.h"

#include <array>
#include <cstddef>
#include <numbers>
#include <utility>

namespace circuit::game {
namespace {

constexpr glm::vec2 mirrored(glm::vec2 point) {
    return {-point.x, point.y};
}

std::string hundreds(double value) {
    return std::format("{:.0f}", std::round(value / 100.0) * 100.0);
}

bool is_low(const CockpitReadings& r) {
    return r.full_fuel_lb > 0.0 && r.fuel_lb < 0.12 * r.full_fuel_lb;
}

/// A jet from above, its nose at the top, `size` high and wide.
void draw_planform(Pen& pen, glm::vec2 middle, float size, const TextColor& color, float width) {
    constexpr std::array<glm::vec2, 12> kRight{{{0.00F, -0.50F},
                                                {0.05F, -0.38F},
                                                {0.09F, -0.20F},
                                                {0.14F, -0.12F},
                                                {0.38F, 0.12F},
                                                {0.38F, 0.18F},
                                                {0.16F, 0.20F},
                                                {0.16F, 0.28F},
                                                {0.27F, 0.38F},
                                                {0.27F, 0.45F},
                                                {0.10F, 0.44F},
                                                {0.00F, 0.44F}}};
    for (std::size_t i = 0; i + 1 < kRight.size(); ++i) {
        pen.line(middle + kRight.at(i) * size, middle + kRight.at(i + 1) * size, color, width);
        pen.line(middle + mirrored(kRight.at(i)) * size, middle + mirrored(kRight.at(i + 1)) * size, color,
                 width);
    }
}

/// Green when down and locked, amber while it moves, otherwise only an outline.
void draw_gear_lights(Pen& pen, glm::vec2 middle, float apart, float radius, const CockpitReadings& r) {
    for (const glm::vec2 wheel : {glm::vec2(0.0F, -1.0F), glm::vec2(-0.7F, 0.5F), glm::vec2(0.7F, 0.5F)}) {
        const glm::vec2 at = middle + wheel * apart;
        if (r.gear_extension > 0.0) {
            pen.fill(at - radius, at + radius, r.gear_extension >= 1.0 ? kGreen : kAmber);
        } else {
            pen.circle(at, radius, kDim);
        }
    }
}

void draw_flight_controls(Pen& pen, const CockpitReadings& r) {
    const float edge = pen.half_width();
    pen.left({-edge + 4.0F, -41.0F}, 7.0F, "FCS", kGreen);
    draw_planform(pen, {0.0F, 2.0F}, 88.0F, kGreen, 1.2F);
    draw_gear_lights(pen, {0.0F, -4.0F}, 14.0F, 3.0F, r);
    // How far the stick and the pedals move the surfaces, as bars from the middle of each.
    const auto bar = [&](glm::vec2 at, double share) {
        const float length = 11.0F * static_cast<float>(std::clamp(share, -1.0, 1.0));
        pen.fill({at.x - 2.0F, std::min(at.y, at.y + length)}, {at.x + 2.0F, std::max(at.y, at.y + length)},
                 kCyan);
        pen.line(at - glm::vec2(4.0F, 0.0F), at + glm::vec2(4.0F, 0.0F), kInk, 1.0F);
    };
    bar({-43.0F, 18.0F}, r.hands.roll);
    bar({43.0F, 18.0F}, -r.hands.roll);
    bar({-32.0F, 40.0F}, -r.hands.pitch);
    bar({32.0F, 40.0F}, -r.hands.pitch);
    if (r.hook > 0.0) {
        pen.right({edge - 4.0F, -41.0F}, 7.0F, "HOOK", r.hook >= 1.0 ? kGreen : kAmber);
    }
    if (r.speed_brake > 0.02) {
        pen.right({edge - 4.0F, -30.0F}, 7.0F, "BRAKE", kAmber);
    }
}

void draw_navigation(Pen& pen, const CockpitReadings& r) {
    const float edge = pen.half_width();
    pen.left({-edge + 4.0F, -41.0F}, 7.0F, "NAV", kGreen);
    pen.right({edge - 4.0F, -41.0F}, 7.0F, heading_text(r.heading_rad), kInk);
    const glm::vec2 middle(-edge * 0.42F, 8.0F);
    constexpr float kRadius = 28.0F;
    pen.circle(middle, kRadius, kDim);
    for (int i = 0; i < 12; ++i) {
        const double angle = std::numbers::pi / 6.0 * i;
        pen.line(middle + on_rose(kRadius, angle), middle + on_rose(kRadius - 4.0F, angle), kInk, 1.0F);
    }
    const auto next = steering(r);
    if (!next) {
        pen.text({edge * 0.5F, 8.0F}, 7.0F, "NO PLACE", kDim);
        return;
    }
    if (!r.route.empty()) {
        pen.right({edge - 4.0F, -28.0F}, 7.0F, next->name, kMagenta);
    }
    const double turn = next->bearing_rad - r.heading_rad;
    const glm::vec2 tip = on_rose(kRadius - 5.0F, turn);
    pen.line(middle - tip, middle + tip, kCyan, 1.8F);
    pen.line(middle + tip, middle + on_rose(kRadius - 13.0F, turn - 0.35), kCyan, 1.8F);
    pen.line(middle + tip, middle + on_rose(kRadius - 13.0F, turn + 0.35), kCyan, 1.8F);
    pen.right({edge - 4.0F, -14.0F}, 8.0F, heading_text(next->bearing_rad), kCyan);
    const double miles = next->distance_m / kMetersPerMile;
    pen.right({edge - 4.0F, 2.0F}, 8.0F, std::format("{:.1f} NM", miles), kCyan);
    const double knots = std::hypot(r.velocity_body_m_s.x, r.velocity_body_m_s.z) * 3600.0 / kMetersPerMile;
    if (knots > 60.0) {
        const long seconds = std::lround(miles / knots * 3600.0);
        pen.right({edge - 4.0F, 18.0F}, 8.0F, std::format("{}:{:02}", seconds / 60, seconds % 60), kGreen);
    }
    pen.right({edge - 4.0F, 34.0F}, 8.0F, std::format("{:.0f} KT", knots), kGreen);
}

void draw_small_attitude(Pen& pen, const CockpitReadings& r) {
    const float edge = pen.half_width();
    const glm::vec2 up(-std::sin(r.bank_rad), -std::cos(r.bank_rad));
    const glm::vec2 along(-up.y, up.x);
    const auto pitch_deg = static_cast<float>(glm::degrees(r.pitch_rad));
    constexpr float kUnitsPerDegree = 2.4F;
    for (int degrees = -90; degrees <= 90; degrees += 10) {
        const glm::vec2 middle = up * ((static_cast<float>(degrees) - pitch_deg) * kUnitsPerDegree);
        if (glm::length(middle) > 36.0F && degrees != 0) {
            continue;
        }
        const float half = degrees == 0 ? 60.0F : 15.0F;
        for (const float side : {-1.0F, 1.0F}) {
            pen.line(middle + along * (side * 7.0F), middle + along * (side * half), kGreen, 1.1F);
        }
        if (degrees != 0) {
            pen.text(middle + along * 23.0F, 6.5F, std::format("{}", std::abs(degrees)), kGreen);
        }
    }
    // Where the aircraft goes, as on the visor.
    pen.circle({0.0F, 0.0F}, 3.5F, kInk);
    pen.line({-10.0F, 0.0F}, {-3.5F, 0.0F}, kInk, 1.2F);
    pen.line({3.5F, 0.0F}, {10.0F, 0.0F}, kInk, 1.2F);
    pen.boxed({-edge + 16.0F, 0.0F}, {13.0F, 6.5F}, 7.5F, std::format("{}", std::lround(r.airspeed_kt)),
              kGreen);
    pen.boxed({edge - 19.0F, 0.0F}, {16.5F, 6.5F}, 7.5F,
              std::format("{}", std::lround(r.altitude_ft / 10.0) * 10), kGreen);
    pen.boxed({0.0F, -41.0F}, {11.0F, 6.5F}, 7.5F, heading_text(r.heading_rad), kGreen);
}

void draw_small_engine(Pen& pen, const CockpitReadings& r) {
    const float edge = pen.half_width();
    pen.left({-edge + 4.0F, -41.0F}, 7.0F, "ENG", kGreen);
    const std::array<std::pair<std::string_view, double>, 5> rows{{{"RPM", r.engine_rpm_percent},
                                                                   {"EGT", r.turbine_temperature_c},
                                                                   {"FF", r.fuel_flow_pph},
                                                                   {"NOZ", r.nozzle_percent},
                                                                   {"OIL", r.oil_pressure_psi}}};
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const float y = -24.0F + 15.0F * static_cast<float>(i);
        pen.left({-edge + 8.0F, y}, 7.0F, rows.at(i).first, kCyan);
        pen.right({edge - 8.0F, y}, 8.0F,
                  i == 2 ? hundreds(rows.at(i).second) : std::format("{:.0f}", rows.at(i).second), kGreen);
    }
}

/// The wing from behind with a mark for each store, and their number under it.
void draw_small_stores(Pen& pen, const CockpitReadings& r) {
    const float edge = pen.half_width();
    pen.left({-edge + 4.0F, -41.0F}, 7.0F, "SMS", kGreen);
    pen.right({edge - 4.0F, -41.0F}, 7.0F, r.armed ? "ARM" : "SAFE", r.armed ? kAmber : kGreen);
    const std::span<const aircraft::StationPlace> stations = r.loadout.carriage().stations;
    double widest = 1.0;
    for (const aircraft::StationPlace& place : stations) {
        widest = std::max(widest, std::abs(place.left_m));
    }
    pen.line({-edge + 6.0F, -10.0F}, {-9.0F, -16.0F}, kGreen, 1.2F);
    pen.line({edge - 6.0F, -10.0F}, {9.0F, -16.0F}, kGreen, 1.2F);
    pen.circle({0.0F, -13.0F}, 10.0F, kGreen);
    // Those in the bays are close together: a second row, farther apart than they are.
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const bool bay = stations[i].mounting == aircraft::Mounting::kBay;
        const auto across = static_cast<float>(-stations[i].left_m / widest);
        const float x =
            bay ? std::copysign(12.0F + 30.0F * std::abs(across), across) : across * (edge - 12.0F);
        const float y = bay ? 24.0F : 0.0F;
        const int left = r.loadout.remaining(static_cast<aircraft::Station>(i));
        const TextColor& color = left > 0 ? kGreen : kDim;
        pen.line({x, y - 5.0F}, {x, y + 5.0F}, color, left > 0 ? 3.2F : 1.0F);
        if (left > 0) {
            pen.line({x - 3.0F, y + 5.0F}, {x + 3.0F, y + 5.0F}, color, 1.2F);
            pen.text({x, y + 12.5F}, 6.5F, std::format("{}", left), kInk);
        }
    }
    if (r.bay_opening > 0.0) {
        pen.text({0.0F, 44.0F}, 6.5F, "BAYS OPEN", kAmber);
    }
}

void draw_small_fuel(Pen& pen, const CockpitReadings& r) {
    const float edge = pen.half_width();
    pen.left({-edge + 4.0F, -41.0F}, 7.0F, "FUEL", kGreen);
    const bool low = is_low(r);
    const float part =
        r.full_fuel_lb > 0.0 ? static_cast<float>(std::clamp(r.fuel_lb / r.full_fuel_lb, 0.0, 1.0)) : 0.0F;
    // The tank empties from the top.
    const glm::vec2 from(-edge + 10.0F, -26.0F);
    const glm::vec2 to(-edge + 42.0F, 42.0F);
    pen.fill(from, to, kBox);
    pen.fill({from.x, to.y - (to.y - from.y) * part}, to, low ? kAlarm : kFuelViolet);
    pen.line(from, {to.x, from.y}, kInk, 1.0F);
    pen.line({to.x, from.y}, to, kInk, 1.0F);
    pen.line(to, {from.x, to.y}, kInk, 1.0F);
    pen.line({from.x, to.y}, from, kInk, 1.0F);
    pen.right({edge - 5.0F, -18.0F}, 9.0F, hundreds(r.fuel_lb), low ? kAlarm : kGreen);
    pen.right({edge - 5.0F, -4.0F}, 6.5F, "TOTAL LB", kCyan);
    pen.right({edge - 5.0F, 18.0F}, 9.0F, hundreds(r.gross_weight_lb), kGreen);
    pen.right({edge - 5.0F, 32.0F}, 6.5F, "GROSS LB", kCyan);
}

/// Cells from left to right: engine, fuel, stores, flight controls, cautions, then radios, place, clock.
void draw_status_strip(Pen& pen, const CockpitReadings& r, double local_time_h) {
    const float whole = 2.0F * pen.half_width();
    const float from = -pen.half_width();
    constexpr float kLetters = 22.0F;
    constexpr float kUpper = -24.0F;
    constexpr float kLower = 22.0F;
    constexpr std::array<double, 9> kEdges{0.07, 0.19, 0.29, 0.37, 0.56, 0.60, 0.74, 0.87, 1.0};
    const auto x = [&](double share) { return from + whole * static_cast<float>(share); };
    for (std::size_t i = 0; i + 1 < kEdges.size(); ++i) {
        pen.line({x(kEdges.at(i)), -50.0F}, {x(kEdges.at(i)), 50.0F}, kPortalLine, 2.0F);
    }
    // Engine: how much of its speed it has.
    const glm::vec2 dial(x(0.022), 2.0F);
    const double turned = std::lerp(-2.35, 1.57, std::clamp(r.engine_rpm_percent / 110.0, 0.0, 1.0));
    pen.circle(dial, 33.0F, kGreen);
    pen.line(dial, dial + on_rose(30.0F, turned), kGreen, 5.0F);
    pen.right({x(0.066), 2.0F}, kLetters, std::format("{:.0f}", r.engine_rpm_percent), kGreen);
    // Fuel, as a bar of what is left.
    const bool low = is_low(r);
    const double part = r.full_fuel_lb > 0.0 ? std::clamp(r.fuel_lb / r.full_fuel_lb, 0.0, 1.0) : 0.0;
    pen.fill({x(0.076), 8.0F}, {x(0.184), 32.0F}, kBox);
    pen.fill({x(0.076), 8.0F}, {x(0.076 + 0.108 * part), 32.0F}, low ? kAlarm : kFuelViolet);
    pen.left({x(0.076), kUpper}, kLetters, "FUEL", kCyan);
    pen.right({x(0.184), kUpper}, kLetters, hundreds(r.fuel_lb), low ? kAlarm : kGreen);
    int stores = 0;
    for (std::size_t i = 0; i < r.loadout.station_count(); ++i) {
        stores += r.loadout.remaining(static_cast<aircraft::Station>(i));
    }
    pen.left({x(0.197), kUpper}, kLetters, "STORES", kCyan);
    pen.right({x(0.283), kUpper}, kLetters, std::format("{}", stores), kGreen);
    pen.left({x(0.197), kLower}, kLetters, r.armed ? "ARM" : "SAFE", r.armed ? kAmber : kGreen);
    if (r.bay_opening > 0.0) {
        pen.right({x(0.283), kLower}, kLetters, "BAYS", kAmber);
    }
    draw_planform(pen, {x(0.33), 0.0F}, 84.0F, kGreen, 3.0F);
    draw_gear_lights(pen, {x(0.33), 4.0F}, 17.0F, 5.0F, r);
    // The word that matters most now.
    const bool out = r.engine_rpm_percent <= 0.0;
    const bool gear_moves = r.gear_extension > 0.0 && r.gear_extension < 1.0;
    const auto [word, color] = out                       ? std::pair{"ENGINE OUT", kAlarm}
                               : low                     ? std::pair{"FUEL LOW", kAlarm}
                               : gear_moves              ? std::pair{"GEAR MOVING", kAmber}
                               : r.bay_opening > 0.0     ? std::pair{"BAYS OPEN", kAmber}
                               : r.gear_extension >= 1.0 ? std::pair{"GEAR DOWN", kGreen}
                                                         : std::pair{"NO CAUTIONS", kGreen};
    pen.text({x(0.465), kUpper}, kLetters, "ICAWS", kCyan);
    pen.text({x(0.465), kLower}, kLetters, word, color);
    for (const float side : {-1.0F, 1.0F}) { // Changes the two halves over.
        const float middle = x(0.58);
        pen.line({middle - 16.0F, side * 15.0F}, {middle + 16.0F, side * 15.0F}, kCyan, 3.0F);
        pen.line({middle + side * 16.0F, side * 15.0F}, {middle + side * 6.0F, side * 15.0F - 9.0F}, kCyan,
                 3.0F);
        pen.line({middle + side * 16.0F, side * 15.0F}, {middle + side * 6.0F, side * 15.0F + 9.0F}, kCyan,
                 3.0F);
    }
    pen.left({x(0.606), kUpper}, kLetters, "A", kCyan);
    pen.right({x(0.732), kUpper}, kLetters, "305.00", kGreen);
    pen.left({x(0.606), kLower}, kLetters, "B", kCyan);
    pen.right({x(0.732), kLower}, kLetters, "124.00", kGreen);
    const auto next = steering(r);
    pen.left({x(0.747), kUpper}, kLetters, r.route.empty() ? "RWY" : "STPT", kCyan);
    if (next) {
        pen.right({x(0.863), kUpper}, kLetters, heading_text(next->bearing_rad), kGreen);
        pen.right({x(0.863), kLower}, kLetters, std::format("{:.1f} NM", next->distance_m / kMetersPerMile),
                  kGreen);
    } else {
        pen.right({x(0.863), kUpper}, kLetters, "---", kDim);
    }
    const auto seconds = static_cast<long>(local_time_h * 3600.0) % 86'400;
    pen.right({x(0.993), kUpper}, kLetters,
              std::format("{:02}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60), kInk);
    pen.right({x(0.993), kLower}, kLetters, std::format("G {:.1f}", r.load_factor), kGreen);
}

} // namespace

void draw_small_page(Pen& pen, GlassPage page, const CockpitReadings& readings, double local_time_h) {
    switch (page) {
    case GlassPage::kStatusStrip:
        draw_status_strip(pen, readings, local_time_h);
        break;
    case GlassPage::kFlightControls:
        draw_flight_controls(pen, readings);
        break;
    case GlassPage::kNavigation:
        draw_navigation(pen, readings);
        break;
    case GlassPage::kSmallAttitude:
        draw_small_attitude(pen, readings);
        break;
    case GlassPage::kSmallEngine:
        draw_small_engine(pen, readings);
        break;
    case GlassPage::kSmallStores:
        draw_small_stores(pen, readings);
        break;
    case GlassPage::kSmallFuel:
        draw_small_fuel(pen, readings);
        break;
    default:
        break; // glass_displays.cpp draws the others.
    }
}

} // namespace circuit::game

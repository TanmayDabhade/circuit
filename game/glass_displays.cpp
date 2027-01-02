#include "game/glass_displays.h"

#include "game/cockpit_displays.h"
#include "game/glass_pen.h"
#include "game/text_canvas.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <numeric>
#include <string>

namespace circuit::game {
namespace {

void draw_attitude(Pen& pen, const CockpitReadings& r) {
    constexpr float kUnitsPerDegree = 2.0F;
    // Towards the sky, and along the horizon to the right.
    const glm::vec2 up(-std::sin(r.bank_rad), -std::cos(r.bank_rad));
    const glm::vec2 along(-up.y, up.x);
    const auto pitch_deg = static_cast<float>(glm::degrees(r.pitch_rad));
    const float edge = pen.half_width();
    pen.rows(-50.0F, 50.0F, [&](float y, float below) {
        const auto height = [&](float x) { return x * up.x + y * up.y + pitch_deg * kUnitsPerDegree; };
        const bool sky_left = height(-edge) >= 0.0F;
        const bool sky_right = height(edge) >= 0.0F;
        if (sky_left == sky_right) {
            pen.fill({-edge, y}, {edge, below}, sky_left ? kSky : kEarth);
            return;
        }
        const float split = -edge + 2.0F * edge * height(-edge) / (height(-edge) - height(edge));
        pen.fill({-edge, y}, {split, below}, sky_left ? kSky : kEarth);
        pen.fill({split, y}, {edge, below}, sky_right ? kSky : kEarth);
    });
    for (int degrees = -90; degrees <= 90; degrees += 5) {
        const glm::vec2 middle = up * ((static_cast<float>(degrees) - pitch_deg) * kUnitsPerDegree);
        if (degrees != 0 && glm::length(middle) > 30.0F) {
            continue;
        }
        const float half = degrees == 0 ? 90.0F : degrees % 10 == 0 ? 13.0F : 6.0F;
        pen.line(middle - along * half, middle + along * half, kInk);
        if (degrees != 0 && degrees % 10 == 0) {
            for (const float side : {-17.0F, 17.0F}) {
                pen.text(middle + along * side, 3.6F, std::format("{}", std::abs(degrees)), kInk);
            }
        }
    }
    // Bank, on a scale that stays.
    for (const int degrees : {-60, -45, -30, -20, -10, 0, 10, 20, 30, 45, 60}) {
        const double angle = glm::radians(static_cast<double>(degrees));
        pen.line(on_rose(36.0F, angle), on_rose(degrees % 30 == 0 ? 40.0F : 38.5F, angle), kInk);
    }
    const double shown_bank = std::clamp(-r.bank_rad, glm::radians(-65.0), glm::radians(65.0));
    const glm::vec2 tip = on_rose(35.5F, shown_bank);
    pen.line(tip, on_rose(31.5F, shown_bank - 0.05), kAmber);
    pen.line(tip, on_rose(31.5F, shown_bank + 0.05), kAmber);
    // The aircraft.
    for (const float side : {-1.0F, 1.0F}) {
        pen.line({side * 7.0F, 0.0F}, {side * 18.0F, 0.0F}, kAmber, 1.3F);
        pen.line({side * 7.0F, 0.0F}, {side * 7.0F, 3.0F}, kAmber, 1.3F);
    }
    pen.fill({-0.8F, -0.8F}, {0.8F, 0.8F}, kAmber);
    pen.boxed({-edge + 12.0F, 0.0F}, {10.0F, 4.6F}, 5.2F, std::format("{}", std::lround(r.airspeed_kt)),
              kGreen);
    pen.boxed({edge - 13.0F, 0.0F}, {11.5F, 4.6F}, 5.2F,
              std::format("{}", std::lround(r.altitude_ft / 10.0) * 10), kGreen);
    pen.boxed({0.0F, -44.5F}, {8.0F, 4.2F}, 5.0F, heading_text(r.heading_rad), kGreen);
    pen.left({-edge + 2.0F, 40.0F}, 4.0F, std::format("M {:.2f}", r.mach), kInk);
    pen.left({-edge + 2.0F, 46.0F}, 4.0F, std::format("G {:.1f}", r.load_factor), kInk);
    pen.right({edge - 2.0F, 40.0F}, 4.0F, std::format("{:+} FPM", std::lround(r.climb_fpm / 100.0) * 100),
              kInk);
    pen.right({edge - 2.0F, 46.0F}, 4.0F, std::format("AOA {:.1f}", r.angle_of_attack_deg), kInk);
}

/// The legs still to fly, heading up, cut off at the rose.
void draw_route(Pen& pen, const CockpitReadings& r, glm::vec2 middle, float rose, double range_mi) {
    const auto place = [&](const SteerPoint& point) {
        const double turn = point.bearing_rad - r.heading_rad;
        return on_rose(static_cast<float>(point.distance_m / kMetersPerMile / range_mi) * rose, turn);
    };
    glm::vec2 from(0.0F);
    for (std::size_t i = r.next_point; i < r.route.size(); ++i) {
        const glm::vec2 to = place(r.route[i]);
        if (const auto shown = inside_circle(from, to, rose)) {
            pen.line(middle + shown->first, middle + shown->second, kMagenta,
                     i == r.next_point ? 0.9F : 0.5F);
        }
        if (glm::length(to) < rose) {
            pen.fill(middle + to - 1.1F, middle + to + 1.1F, kMagenta);
        }
        from = to;
    }
}

void draw_situation(Pen& pen, const CockpitReadings& r) {
    constexpr float kRose = 36.0F;
    const glm::vec2 middle(0.0F, 4.0F);
    const auto next = steering(r);
    double range_mi = 10.0;
    const double reach = r.route.empty() ? 1.0 : 0.75; // The leg after the next is of interest too.
    if (next) {
        while (next->distance_m / kMetersPerMile > reach * range_mi && range_mi < 160.0) {
            range_mi *= 2.0;
        }
    }
    pen.circle(middle, kRose, kDim);
    pen.circle(middle, kRose / 2.0F, kDim);
    for (int degrees = 0; degrees < 360; degrees += 10) {
        const double angle = glm::radians(static_cast<double>(degrees)) - r.heading_rad;
        pen.line(middle + on_rose(kRose, angle),
                 middle + on_rose(degrees % 30 == 0 ? kRose - 3.0F : kRose - 1.6F, angle), kInk, 0.4F);
        if (degrees % 90 == 0) {
            constexpr std::array<std::string_view, 4> kNames{"N", "E", "S", "W"};
            pen.text(middle + on_rose(kRose - 6.5F, angle), 4.6F,
                     kNames.at(static_cast<std::size_t>(degrees / 90)), kGreen);
        } else if (degrees % 30 == 0) {
            pen.text(middle + on_rose(kRose - 6.0F, angle), 3.2F, std::format("{}", degrees / 10), kInk);
        }
    }
    pen.boxed({0.0F, -42.5F}, {8.0F, 4.2F}, 5.0F, heading_text(r.heading_rad), kGreen);
    pen.line({0.0F, -38.0F}, {0.0F, middle.y - kRose}, kGreen);
    const float edge = pen.half_width();
    draw_route(pen, r, middle, kRose, range_mi);
    if (r.runway) {
        const double turn = r.runway->bearing_rad - r.heading_rad;
        const auto away = static_cast<float>(r.runway->distance_m / kMetersPerMile / range_mi) * kRose;
        const glm::vec2 place = middle + on_rose(std::min(away, kRose), turn);
        if (r.route.empty()) {
            pen.line(middle, place, kCyan, 0.4F);
        }
        for (int i = 0; i < 4; ++i) {
            pen.line(place + on_rose(2.6F, glm::radians(i * 90.0)),
                     place + on_rose(2.6F, glm::radians((i + 1) * 90.0)), kCyan, 0.8F);
        }
    }
    if (next) {
        const TextColor& color = r.route.empty() ? kCyan : kMagenta;
        pen.left({-edge + 2.0F, -45.0F}, 3.8F, next->name, color);
        pen.left(
            {-edge + 2.0F, -39.0F}, 3.8F,
            std::format("{} {:.1f} NM", heading_text(next->bearing_rad), next->distance_m / kMetersPerMile),
            color);
        if (!r.route.empty()) {
            pen.left({-edge + 2.0F, -33.0F}, 3.8F,
                     std::format("{} FT", std::lround(next->altitude_ft / 10.0) * 10), color);
        }
    }
    pen.right({edge - 2.0F, -45.0F}, 3.8F, std::format("{:.0f} NM", range_mi), kInk);
    // This aircraft.
    pen.line(middle + glm::vec2(0.0F, -3.5F), middle + glm::vec2(0.0F, 3.5F), kInk, 0.9F);
    pen.line(middle + glm::vec2(-3.2F, 0.5F), middle + glm::vec2(3.2F, 0.5F), kInk, 0.9F);
    pen.line(middle + glm::vec2(-1.5F, 3.0F), middle + glm::vec2(1.5F, 3.0F), kInk, 0.9F);
}

void draw_stores(Pen& pen, const CockpitReadings& r) {
    const aircraft::Loadout& load = r.loadout;
    const float edge = pen.half_width();
    pen.text({0.0F, -45.0F}, 4.6F, "STORES", kGreen);
    pen.left({-edge + 2.0F, -45.0F}, 4.0F, r.armed ? "ARM" : "SAFE", kGreen);
    const std::size_t half = (load.station_count() + 1) / 2;
    bool has_bays = false;
    // Left stations on the left and right ones on the right, the outermost first.
    const std::span<const aircraft::StationPlace> stations = load.carriage().stations;
    std::vector<std::size_t> order(stations.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, std::ranges::greater{},
                             [&](std::size_t i) { return std::abs(stations[i].left_m); });
    for (const double side : {1.0, -1.0}) {
        std::size_t row = 0;
        for (const std::size_t index : order) {
            const aircraft::StationPlace& place = stations[index];
            if (place.left_m * side < 0.0 || (place.left_m == 0.0 && side < 0.0)) {
                continue;
            }
            const int remaining = load.remaining(static_cast<aircraft::Station>(index));
            const aircraft::StoreFit& fit = load.at(static_cast<aircraft::Station>(index));
            const float y =
                -33.0F + 66.0F / static_cast<float>(std::max<std::size_t>(half, 4)) * static_cast<float>(row);
            const bool bay = place.mounting == aircraft::Mounting::kBay;
            has_bays = has_bays || bay;
            const float x = static_cast<float>(-side) * edge * 0.52F;
            pen.text({x, y}, 3.0F, std::format("{}{}", bay ? "BAY " : "", place.name), kDim);
            pen.text({x, y + 5.0F}, 3.9F,
                     remaining == 0 ? "---" : std::format("{} {}", remaining, fit.type->name),
                     remaining == 0 ? kDim : kGreen);
            ++row;
        }
    }
    pen.line({0.0F, -38.0F}, {0.0F, 28.0F}, kDim, 0.4F);
    if (has_bays) {
        const bool shut = r.bay_opening <= 0.0;
        pen.right({edge - 2.0F, -45.0F}, 4.0F,
                  shut                  ? "BAYS SHUT"
                  : r.bay_opening < 1.0 ? "BAYS"
                                        : "BAYS OPEN",
                  shut ? kGreen : kAmber);
    }
    pen.text({0.0F, 43.0F}, 4.0F,
             std::format("GROSS {:.0f} LB", std::round(r.gross_weight_lb / 100.0) * 100.0), kCyan);
}

/// Three round dials above and two below, for an aircraft with one engine.
void draw_engine_dials(Pen& pen, const CockpitReadings& r) {
    struct Dial {
        std::string_view name;
        glm::vec2 middle;
        double value;
        double full;
        bool high;
    };
    const float apart = pen.half_width() * 0.63F;
    const std::array<Dial, 5> dials{{
        {"RPM %", {-apart, -18.0F}, r.engine_rpm_percent, 110.0, false},
        {"TEMP C", {0.0F, -18.0F}, r.turbine_temperature_c, 1100.0, r.turbine_temperature_c > 1050.0},
        {"NOZZLE %", {apart, -18.0F}, r.nozzle_percent, 100.0, false},
        {"FLOW PPH", {-apart, 22.0F}, std::round(r.fuel_flow_pph / 100.0) * 100.0, 60'000.0, false},
        {"OIL PSI", {0.0F, 22.0F}, r.oil_pressure_psi, 100.0, false},
    }};
    constexpr float kRadius = 11.0F;
    constexpr double kFrom = -2.35; // The scale is open at the lower left, where the number stands.
    constexpr double kTo = 1.57;
    for (const Dial& dial : dials) {
        const TextColor& color = dial.high ? kAmber : kGreen;
        const double end = std::lerp(kFrom, kTo, std::clamp(dial.value / dial.full, 0.0, 1.0));
        constexpr int kPieces = 24;
        for (int i = 0; i < kPieces; ++i) {
            const double a = std::lerp(kFrom, kTo, static_cast<double>(i) / kPieces);
            const double b = std::lerp(kFrom, kTo, static_cast<double>(i + 1) / kPieces);
            pen.line(dial.middle + on_rose(kRadius, a), dial.middle + on_rose(kRadius, b), color, 0.5F);
        }
        pen.line(dial.middle, dial.middle + on_rose(kRadius - 1.5F, end), color, 1.0F);
        pen.text(dial.middle + glm::vec2(0.0F, -15.5F), 4.2F, std::format("{:.0f}", dial.value), color);
        pen.text(dial.middle + glm::vec2(0.0F, 15.5F), 3.4F, dial.name, kCyan);
    }
    const bool runs = r.engine_rpm_percent > 0.0;
    pen.boxed({apart, 22.0F}, {13.5F, 5.0F}, 3.2F, runs ? "NO FAULTS" : "FLAMEOUT", runs ? kGreen : kAlarm);
}

void draw_engines(Pen& pen, const CockpitReadings& r, int engines) {
    pen.text({0.0F, -45.0F}, 4.6F, engines > 1 ? "ENGINES" : "ENGINE", kGreen);
    if (engines == 1) {
        draw_engine_dials(pen, r);
        return;
    }
    struct Row {
        std::string_view name;
        std::string value;
        double part;
        bool high;
    };
    const std::array<Row, 5> rows{{
        {"RPM %", std::format("{:.0f}", r.engine_rpm_percent), r.engine_rpm_percent / 110.0, false},
        {"TEMP C", std::format("{:.0f}", r.turbine_temperature_c), r.turbine_temperature_c / 1100.0,
         r.turbine_temperature_c > 1050.0},
        {"FLOW PPH", std::format("{:.0f}", std::round(r.fuel_flow_pph / engines / 100.0) * 100.0),
         r.fuel_flow_pph / engines / 60'000.0, false},
        {"NOZZLE %", std::format("{:.0f}", r.nozzle_percent), r.nozzle_percent / 100.0, false},
        {"OIL PSI", std::format("{:.0f}", r.oil_pressure_psi), r.oil_pressure_psi / 100.0, false},
    }};
    const float half_bar = pen.half_width() * 0.30F;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const Row& row = rows.at(i);
        const float y = -33.0F + 15.5F * static_cast<float>(i);
        pen.text({0.0F, y}, 3.4F, row.name, kInk);
        for (int engine = 0; engine < engines; ++engine) {
            const float middle = (engine == 0 ? -0.55F : 0.55F) * pen.half_width();
            const TextColor& color = row.high ? kAmber : kGreen;
            pen.text({middle, y}, 4.6F, row.value, color);
            pen.fill({middle - half_bar, y + 4.0F}, {middle + half_bar, y + 6.4F}, kBox);
            pen.fill(
                {middle - half_bar, y + 4.0F},
                {middle - half_bar + 2.0F * half_bar * static_cast<float>(std::clamp(row.part, 0.0, 1.0)),
                 y + 6.4F},
                color);
        }
    }
    pen.text({0.0F, 44.0F}, 3.6F, r.engine_rpm_percent > 0.0 ? "NO FAULTS" : "FLAMEOUT",
             r.engine_rpm_percent > 0.0 ? kGreen : kAlarm);
}

void draw_fuel(Pen& pen, const CockpitReadings& r) {
    pen.text({0.0F, -45.0F}, 4.6F, "FUEL", kGreen);
    const auto pounds = [](double value) {
        return std::format("{:.0f} LB", std::round(value / 100.0) * 100.0);
    };
    constexpr double kPoundsPerKg = 2.2046226218;
    // The simulation has one tank. The outer ones empty first.
    const double outside = r.loadout.fuel_kg() * kPoundsPerKg;
    const double left_outside = std::max(r.fuel_lb - std::max(r.full_fuel_lb - outside, 0.0), 0.0);
    const bool low = r.full_fuel_lb > 0.0 && r.fuel_lb < 0.12 * r.full_fuel_lb;
    const float edge = pen.half_width();
    const auto row = [&](float y, std::string_view name, const std::string& value, const TextColor& color) {
        pen.left({-edge + 5.0F, y}, 4.2F, name, kInk);
        pen.right({edge - 5.0F, y}, 4.8F, value, color);
    };
    row(-32.0F, "TOTAL", pounds(r.fuel_lb), low ? kAlarm : kGreen);
    const float part =
        r.full_fuel_lb > 0.0 ? static_cast<float>(std::clamp(r.fuel_lb / r.full_fuel_lb, 0.0, 1.0)) : 0.0F;
    pen.fill({-edge + 5.0F, -26.0F}, {edge - 5.0F, -22.0F}, kBox);
    pen.fill({-edge + 5.0F, -26.0F}, {-edge + 5.0F + (2.0F * edge - 10.0F) * part, -22.0F},
             low ? kAlarm : kGreen);
    row(-13.0F, "INTERNAL", pounds(r.fuel_lb - left_outside), kGreen);
    row(-3.0F, "TANKS", pounds(left_outside), kGreen);
    row(7.0F, "FLOW", std::format("{:.0f} PPH", std::round(r.fuel_flow_pph / 100.0) * 100.0), kGreen);
    const long minutes = r.fuel_flow_pph > 0.0 ? std::lround(r.fuel_lb / r.fuel_flow_pph * 60.0) : 0;
    row(17.0F, "LASTS", r.fuel_flow_pph > 0.0 ? std::format("{}:{:02}", minutes / 60, minutes % 60) : "-",
        kCyan);
    row(27.0F, "GROSS", pounds(r.gross_weight_lb), kCyan);
    if (low) {
        pen.text({0.0F, 42.0F}, 5.0F, "FUEL LOW", kAlarm);
    }
}

void draw_cautions(Pen& pen, const CockpitReadings& r) {
    std::vector<std::pair<std::string_view, TextColor>> lines;
    const auto show = [&](bool when, std::string_view text, const TextColor& color) {
        if (when) {
            lines.emplace_back(text, color);
        }
    };
    show(r.engine_rpm_percent <= 0.0, "ENGINES OUT", kAlarm);
    show(r.full_fuel_lb > 0.0 && r.fuel_lb < 0.12 * r.full_fuel_lb, "FUEL LOW", kAlarm);
    show(!r.on_ground && r.gear_extension <= 0.0 && r.airspeed_kt < 180.0 && r.climb_fpm < 0.0, "GEAR UP",
         kAlarm);
    show(r.gear_extension > 0.0 && r.gear_extension < 1.0, "GEAR MOVING", kAmber);
    show(r.bay_opening > 0.0, "BAYS OPEN", kAmber);
    show(r.gear_extension >= 1.0, "GEAR DOWN", kGreen);
    const float edge = pen.half_width();
    pen.left({-edge + 4.0F, -40.0F}, 7.0F, lines.empty() ? "NO CAUTIONS" : "CAUTIONS", kInk);
    for (std::size_t i = 0; i < std::min<std::size_t>(lines.size(), 4); ++i) {
        pen.left({-edge + 4.0F, -25.0F + 13.0F * static_cast<float>(i)}, 8.0F, lines[i].first,
                 lines[i].second);
    }
    pen.left({-edge + 4.0F, 41.0F}, 7.5F, std::format("{} KT", std::lround(r.airspeed_kt)), kCyan);
    pen.right({edge - 4.0F, 41.0F}, 7.5F, std::format("{} FT", std::lround(r.altitude_ft / 10.0) * 10),
              kCyan);
}

void draw_radios(Pen& pen, const CockpitReadings& r, double local_time_h) {
    const float edge = pen.half_width();
    const auto seconds = static_cast<long>(local_time_h * 3600.0) % 86'400;
    const auto row = [&](float y, std::string_view name, const std::string& value) {
        pen.left({-edge + 4.0F, y}, 7.0F, name, kInk);
        pen.right({edge - 4.0F, y}, 7.5F, value, kGreen);
    };
    row(-27.0F, "UHF", "305.00");
    row(-14.0F, "VHF", "124.00");
    row(-1.0F, "TIME", std::format("{:02}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60));
    row(12.0F, "FUEL", std::format("{:.0f} LB", std::round(r.fuel_lb / 100.0) * 100.0));
    if (const auto next = steering(r)) {
        row(25.0F, next->name, std::format("{:.1f} NM", next->distance_m / kMetersPerMile));
        row(38.0F, "BEARING", heading_text(next->bearing_rad));
    }
}

void draw_engine_fuel(Pen& pen, const CockpitReadings& r, int engines, double local_time_h) {
    const float edge = pen.half_width();
    const std::array<std::pair<std::string_view, double>, 5> rows{{
        {"RPM", r.engine_rpm_percent},
        {"TEMP", r.turbine_temperature_c},
        {"FF X100", r.fuel_flow_pph / engines / 100.0},
        {"NOZ", r.nozzle_percent},
        {"OIL", r.oil_pressure_psi},
    }};
    const float names = -0.42F * edge;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const float y = -36.0F + 18.0F * static_cast<float>(i);
        const std::string value = std::format("{:.0f}", rows.at(i).second);
        pen.text({names, y}, 4.4F, rows.at(i).first, kInk);
        pen.right({names - 14.0F, y}, 9.0F, value, kGreen);
        if (engines > 1) {
            pen.left({names + 14.0F, y}, 9.0F, value, kGreen);
        }
    }
    pen.line({0.18F * edge, -46.0F}, {0.18F * edge, 46.0F}, kDim, 0.6F);
    const auto pounds = [](double value) { return std::format("{:.0f}", std::round(value / 10.0) * 10.0); };
    pen.left({0.24F * edge, -39.0F}, 5.5F, "FUEL LB", kInk);
    const bool low = r.full_fuel_lb > 0.0 && r.fuel_lb < 0.12 * r.full_fuel_lb;
    pen.right({edge - 4.0F, -23.0F}, 10.5F, pounds(r.fuel_lb), low ? kAlarm : kGreen);
    pen.left({0.24F * edge, -5.0F}, 5.5F, "FULL", kInk);
    pen.right({edge - 4.0F, 7.0F}, 8.0F, pounds(r.full_fuel_lb), kGreen);
    const auto seconds = static_cast<long>(local_time_h * 3600.0) % 86'400;
    pen.right({edge - 4.0F, 36.0F}, 8.0F,
              std::format("{:02}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60), kGreen);
}

/// A needle and numbers around a dial. `part` of a turn from the top.
template <typename Name>
void draw_dial(Pen& pen, glm::vec2 middle, float radius, int marks, double part, const Name& name) {
    const float scale = radius / 44.0F;
    pen.circle(middle, radius, kDim);
    for (int i = 0; i < marks; ++i) {
        const double angle = 2.0 * std::numbers::pi * i / marks;
        pen.line(middle + on_rose(radius, angle), middle + on_rose(radius - 5.0F * scale, angle), kInk,
                 1.4F * scale);
        pen.text(middle + on_rose(radius - 11.0F * scale, angle), std::max(6.5F * scale, 4.2F), name(i),
                 kInk);
    }
    const double turn = 2.0 * std::numbers::pi * part;
    pen.line(middle - on_rose(7.0F * scale, turn), middle + on_rose(radius - 17.0F * scale, turn), kInk,
             2.6F * scale);
}

/// Hundreds of knots.
void draw_airspeed_dial(Pen& pen, glm::vec2 middle, float radius, const CockpitReadings& r) {
    draw_dial(pen, middle, radius, 9, std::clamp(r.airspeed_kt / 900.0, 0.0, 0.99),
              [](int i) { return std::format("{}", i); });
    pen.text(middle + glm::vec2(0.0F, radius * 0.36F), radius * 0.125F, "KT", kDim);
}

/// Hundreds of feet, with the whole height in digits.
void draw_altitude_dial(Pen& pen, glm::vec2 middle, float radius, const CockpitReadings& r) {
    draw_dial(pen, middle, radius, 10, r.altitude_ft / 1000.0 - std::floor(r.altitude_ft / 1000.0),
              [](int i) { return std::format("{}", i); });
    pen.boxed(middle + glm::vec2(0.0F, radius * 0.34F), glm::vec2(15.0F, 5.5F) * (radius / 44.0F),
              radius * 0.16F, std::format("{}", std::lround(r.altitude_ft / 10.0) * 10), kInk);
}

void draw_ball(Pen& pen, glm::vec2 middle, float radius, const CockpitReadings& r) {
    // A row at a time.
    const glm::vec2 up(-std::sin(r.bank_rad), -std::cos(r.bank_rad));
    const float scale = radius / 44.0F;
    const auto pitch = static_cast<float>(glm::degrees(r.pitch_rad)) * 0.9F * scale;
    pen.rows(-radius, radius, [&](float y, float below) {
        const float half = std::sqrt(std::max(radius * radius - y * y, 0.0F));
        const auto height = [&](float x) { return x * up.x + y * up.y + pitch; };
        const bool left = height(-half) >= 0.0F;
        const bool right = height(half) >= 0.0F;
        const float split =
            left == right ? half : -half + 2.0F * half * height(-half) / (height(-half) - height(half));
        pen.fill(middle + glm::vec2(-half, y), middle + glm::vec2(split, below), left ? kSky : kEarth);
        pen.fill(middle + glm::vec2(split, y), middle + glm::vec2(half, below), right ? kSky : kEarth);
    });
    pen.circle(middle, radius, kDim);
    for (const float side : {-1.0F, 1.0F}) {
        pen.line(middle + glm::vec2(side * 9.0F * scale, 0.0F),
                 middle + glm::vec2(side * 26.0F * scale, 0.0F), kAmber, 2.6F * scale);
    }
    pen.fill(middle - 1.5F * scale, middle + 1.5F * scale, kAmber);
}

void draw_standby(Pen& pen, const CockpitReadings& r) {
    constexpr float kRadius = 44.0F;
    const float apart = pen.half_width() - kRadius - 3.0F;
    draw_airspeed_dial(pen, {-apart, 0.0F}, kRadius, r);
    draw_altitude_dial(pen, {apart, 0.0F}, kRadius, r);
    draw_ball(pen, {0.0F, 0.0F}, kRadius, r);
}

constexpr float kDialRadius = 43.0F; ///< Of a dial that fills its display.

/// As far round as `to` of a turn, with a mark for every name.
template <std::size_t kMarks>
void draw_open_dial(Pen& pen, const std::array<std::string_view, kMarks>& names, double from, double to,
                    double share) {
    pen.circle({0.0F, 0.0F}, kDialRadius, kDim);
    const auto turn = [&](double at) { return 2.0 * std::numbers::pi * std::lerp(from, to, at); };
    for (std::size_t i = 0; i < kMarks; ++i) {
        const double angle = turn(static_cast<double>(i) / static_cast<double>(kMarks - 1));
        pen.line(on_rose(kDialRadius, angle), on_rose(kDialRadius - 5.0F, angle), kInk, 1.4F);
        pen.text(on_rose(kDialRadius - 12.0F, angle), 8.0F, names.at(i), kInk);
    }
    const double needle = turn(std::clamp(share, 0.0, 1.0));
    pen.line(on_rose(-7.0F, needle), on_rose(kDialRadius - 19.0F, needle), kInk, 2.6F);
}

void draw_angle_of_attack_dial(Pen& pen, const CockpitReadings& r) {
    constexpr std::array<std::string_view, 10> kUnits{"0",  "5",  "10", "15", "20",
                                                      "25", "30", "35", "40", "45"};
    draw_open_dial(pen, kUnits, 0.64, -0.14, (r.angle_of_attack_deg + 10.0) / 45.0);
    pen.text({0.0F, -11.0F}, 6.0F, "AOA", kDim);
}

void draw_cabin_dial(Pen& pen, const CockpitReadings& r) {
    constexpr std::array<std::string_view, 6> kThousands{"0", "10", "20", "30", "40", "50"};
    draw_open_dial(pen, kThousands, -0.5, 0.33, r.cabin_altitude_ft / 50'000.0);
    pen.text({0.0F, 12.0F}, 5.5F, "CABIN", kDim);
}

void draw_fuel_dial(Pen& pen, const CockpitReadings& r) {
    constexpr std::array<std::string_view, 8> kThousands{"0", "2", "4", "6", "8", "10", "12", "14"};
    draw_open_dial(pen, kThousands, -0.36, 0.36, r.fuel_lb / 14'000.0);
    pen.boxed({0.0F, 27.0F}, {21.0F, 7.0F}, 9.0F, std::format("{:.0f}", std::round(r.fuel_lb / 10.0) * 10.0),
              kInk);
}

void draw_clock_dial(Pen& pen, double local_time_h) {
    pen.circle({0.0F, 0.0F}, kDialRadius, kDim);
    for (int i = 0; i < 12; ++i) {
        const double angle = std::numbers::pi * i / 6.0;
        pen.line(on_rose(kDialRadius, angle), on_rose(kDialRadius - 5.0F, angle), kInk, 1.4F);
        pen.text(on_rose(kDialRadius - 12.0F, angle), 8.0F, std::format("{}", i == 0 ? 12 : i), kInk);
    }
    const double hour = std::numbers::pi * std::fmod(local_time_h, 12.0) / 6.0;
    const double minute = 2.0 * std::numbers::pi * (local_time_h - std::floor(local_time_h));
    pen.line({0.0F, 0.0F}, on_rose(18.0F, hour), kInk, 3.4F);
    pen.line({0.0F, 0.0F}, on_rose(28.0F, minute), kInk, 2.2F);
}

void draw_engine_digits(Pen& pen, const CockpitReadings& r, int engines) {
    const std::array<std::pair<std::string_view, double>, 5> rows{{
        {"RPM", r.engine_rpm_percent},
        {"TEMP", r.turbine_temperature_c},
        {"FF", std::round(r.fuel_flow_pph / engines / 100.0) * 100.0},
        {"NOZ", r.nozzle_percent},
        {"OIL", r.oil_pressure_psi},
    }};
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const float y = -35.0F + 17.5F * static_cast<float>(i);
        const std::string value = std::format("{:.0f}", rows.at(i).second);
        pen.text({0.0F, y}, 5.5F, rows.at(i).first, kInk);
        pen.right({-11.0F, y}, 10.0F, value, kInk);
        pen.left({11.0F, y}, 10.0F, value, kInk);
    }
}

void draw_radar_warning_dial(Pen& pen) {
    for (const float radius : {42.0F, 27.0F, 12.0F}) {
        pen.circle({0.0F, 0.0F}, radius, kGreen);
    }
    for (int i = 0; i < 12; ++i) {
        const double angle = std::numbers::pi * i / 6.0;
        pen.line(on_rose(42.0F, angle), on_rose(36.0F, angle), kGreen, 1.8F);
    }
}

/// Thousands of feet a minute: level points to the left, and six are not quite half a turn each way.
void draw_climb_dial(Pen& pen, const CockpitReadings& r) {
    constexpr double kLevelRad = 1.5 * std::numbers::pi;
    constexpr double kRadPerMark = 0.9; // Two thousand feet a minute.
    pen.circle({0.0F, 0.0F}, kDialRadius, kDim);
    constexpr std::array<std::string_view, 7> kNumbers{"6", "4", "2", "0", "2", "4", "6"};
    for (std::size_t i = 0; i < kNumbers.size(); ++i) {
        const double angle = kLevelRad + (static_cast<double>(i) - 3.0) * kRadPerMark;
        pen.line(on_rose(kDialRadius, angle), on_rose(kDialRadius - 5.0F, angle), kInk, 1.4F);
        pen.text(on_rose(kDialRadius - 12.0F, angle), 9.0F, kNumbers.at(i), kInk);
    }
    const double turn = kLevelRad + std::clamp(r.climb_fpm / 2000.0, -3.0, 3.0) * kRadPerMark;
    pen.line(on_rose(-7.0F, turn), on_rose(kDialRadius - 19.0F, turn), kInk, 2.6F);
}

} // namespace

void add_bezel(const GlassDisplay& display, std::size_t number, std::vector<CockpitItem>& items,
               std::vector<PageKey>& page_keys) {
    constexpr double kBorderMm = 14.0;
    constexpr double kKeyMm = 9.5;
    const glm::dvec2 whole = display.size_mm + 2.0 * (display.has_keys ? kBorderMm : 3.0);
    const auto add = [&](Kind kind, glm::dvec2 at, glm::dvec2 size, std::string_view text) {
        items.push_back({display.surface, kind, at.x, at.y, size.x, size.y, 0.0, 0, text});
    };
    add(Kind::kPlate, display.middle_mm, whole, "");
    add(Kind::kWindow, display.middle_mm, display.size_mm, "");
    if (!display.has_keys) {
        return;
    }
    const glm::dvec2 out = display.size_mm / 2.0 + kBorderMm / 2.0;
    for (std::size_t i = 0; i < 5; ++i) {
        const glm::dvec2 along = (static_cast<double>(i) - 2.0) * display.size_mm / 5.6;
        const glm::dvec2 key(kKeyMm);
        page_keys.push_back({items.size(), number, static_cast<int>(i)});
        add(Kind::kLegendKey, display.middle_mm + glm::dvec2(along.x, -out.y), key + glm::dvec2(3.0, 0.0),
            kPageKeys.at(i));
        add(Kind::kLegendKey, display.middle_mm + glm::dvec2(along.x, out.y), key, "");
        add(Kind::kLegendKey, display.middle_mm + glm::dvec2(-out.x, along.y), key, "");
        add(Kind::kLegendKey, display.middle_mm + glm::dvec2(out.x, along.y), key, "");
    }
}

core::MeshData glass_faces(std::span<const GlassDisplay> displays, glm::uvec2 sheet_px,
                           glm::dmat4 (*body_from_surface)(Surface)) {
    core::MeshData mesh;
    for (const GlassDisplay& display : displays) {
        const glm::dmat4 body = body_from_surface(display.surface);
        const glm::dvec2 half = display.size_mm / 2.0;
        const auto placed = [&](double x, double y) {
            // Above the dark window of the panel.
            return glm::dvec3(body * glm::dvec4((display.middle_mm + glm::dvec2(x, y)) * 0.001, 0.0032, 1.0));
        };
        add_picture(mesh,
                    {placed(-half.x, half.y), placed(half.x, half.y), placed(half.x, -half.y),
                     placed(-half.x, -half.y)},
                    glm::vec2(display.sheet_from) / glm::vec2(sheet_px),
                    glm::vec2(display.sheet_from + display.sheet_size) / glm::vec2(sheet_px));
    }
    return mesh;
}

core::Image glass_pictures(std::span<const GlassDisplay> displays, glm::uvec2 sheet_px, int engines,
                           const CockpitReadings& readings, double local_time_h, std::span<const int> pages) {
    TextCanvas canvas(sheet_px);
    canvas.fill({0.0F, 0.0F}, glm::vec2(sheet_px), kBackground);
    for (std::size_t i = 0; i < displays.size(); ++i) {
        Pen pen(canvas, displays[i]);
        switch (static_cast<GlassPage>(pages[i])) {
        case GlassPage::kAttitude:
            draw_attitude(pen, readings);
            break;
        case GlassPage::kSituation:
            draw_situation(pen, readings);
            break;
        case GlassPage::kStores:
            draw_stores(pen, readings);
            break;
        case GlassPage::kEngines:
            draw_engines(pen, readings, engines);
            break;
        case GlassPage::kFuel:
            draw_fuel(pen, readings);
            break;
        case GlassPage::kCautions:
            draw_cautions(pen, readings);
            break;
        case GlassPage::kRadios:
            draw_radios(pen, readings, local_time_h);
            break;
        case GlassPage::kEngineFuel:
            draw_engine_fuel(pen, readings, engines, local_time_h);
            break;
        case GlassPage::kStandby:
            draw_standby(pen, readings);
            break;
        case GlassPage::kAttitudeDial:
            draw_ball(pen, {0.0F, 0.0F}, kDialRadius, readings);
            break;
        case GlassPage::kRadarWarningDial:
            draw_radar_warning_dial(pen);
            break;
        case GlassPage::kAirspeedDial:
            draw_airspeed_dial(pen, {0.0F, 0.0F}, kDialRadius, readings);
            break;
        case GlassPage::kAltitudeDial:
            draw_altitude_dial(pen, {0.0F, 0.0F}, kDialRadius, readings);
            break;
        case GlassPage::kClimbDial:
            draw_climb_dial(pen, readings);
            break;
        case GlassPage::kAngleOfAttackDial:
            draw_angle_of_attack_dial(pen, readings);
            break;
        case GlassPage::kCabinDial:
            draw_cabin_dial(pen, readings);
            break;
        case GlassPage::kClockDial:
            draw_clock_dial(pen, local_time_h);
            break;
        case GlassPage::kFuelDial:
            draw_fuel_dial(pen, readings);
            break;
        case GlassPage::kEngineDigits:
            draw_engine_digits(pen, readings, engines);
            break;
        case GlassPage::kStatusStrip:
        case GlassPage::kFlightControls:
        case GlassPage::kNavigation:
        case GlassPage::kSmallAttitude:
        case GlassPage::kSmallEngine:
        case GlassPage::kSmallStores:
        case GlassPage::kSmallFuel:
            draw_small_page(pen, static_cast<GlassPage>(pages[i]), readings, local_time_h);
            break;
        }
        if (displays[i].framed) {
            pen.frame(kPortalLine);
        }
    }
    return canvas.image();
}

} // namespace circuit::game

#include "game/glass_displays.h"

#include "game/cockpit_displays.h"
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

constexpr TextColor kBackground{0.010F, 0.014F, 0.020F, 1.0F};
constexpr TextColor kGreen{0.30F, 0.95F, 0.42F, 1.0F};
constexpr TextColor kDim{0.32F, 0.52F, 0.58F, 1.0F};
constexpr TextColor kCyan{0.35F, 0.85F, 0.98F, 1.0F};
constexpr TextColor kInk{0.88F, 0.91F, 0.92F, 1.0F};
constexpr TextColor kAmber{1.0F, 0.72F, 0.15F, 1.0F};
constexpr TextColor kAlarm{1.0F, 0.28F, 0.20F, 1.0F};
constexpr TextColor kSky{0.10F, 0.33F, 0.62F, 1.0F};
constexpr TextColor kEarth{0.34F, 0.22F, 0.12F, 1.0F};
constexpr TextColor kBox{0.02F, 0.03F, 0.04F, 1.0F};
constexpr double kMetersPerMile = 1852.0;

/// Draws in units of a hundredth of the display's height, from its middle: x right, y down.
class Pen {
public:
    Pen(TextCanvas& canvas, const GlassDisplay& display)
        : canvas_(&canvas), from_(display.sheet_from), size_(display.sheet_size), unit_(size_.y / 100.0F) {}

    float half_width() const { return size_.x / size_.y * 50.0F; }
    void line(glm::vec2 from, glm::vec2 to, const TextColor& color, float width = 0.55F) {
        // Nothing may reach the neighbour on the sheet.
        const glm::vec2 edge(half_width() - 1.0F, 49.0F);
        if (clip(from, to, edge)) {
            canvas_->line(at(from), at(to), std::max(width * unit_, 1.2F), color);
        }
    }
    void fill(glm::vec2 from, glm::vec2 to, const TextColor& color) {
        const glm::vec2 edge(half_width(), 50.0F);
        from = glm::clamp(from, -edge, edge);
        to = glm::clamp(to, -edge, edge);
        if (to.x > from.x && to.y > from.y) {
            canvas_->fill(at(from), at(to), color);
        }
    }
    void text(glm::vec2 middle, float capital, std::string_view text, const TextColor& color) {
        const float width = text_width_px(text, capital * unit_);
        canvas_->write(at(middle) - glm::vec2(width, capital * unit_) / 2.0F, capital * unit_, text, color);
    }
    void left(glm::vec2 left_middle, float capital, std::string_view text, const TextColor& color) {
        canvas_->write(at(left_middle) - glm::vec2(0.0F, capital * unit_ / 2.0F), capital * unit_, text,
                       color);
    }
    void right(glm::vec2 right_middle, float capital, std::string_view text, const TextColor& color) {
        left(right_middle - glm::vec2(text_width_px(text, capital * unit_) / unit_, 0.0F), capital, text,
             color);
    }
    void boxed(glm::vec2 middle, glm::vec2 half, float capital, std::string_view words,
               const TextColor& color) {
        fill(middle - half, middle + half, kBox);
        const glm::vec2 other(half.x, -half.y);
        line(middle - half, middle + other, color);
        line(middle + other, middle + half, color);
        line(middle + half, middle - other, color);
        line(middle - other, middle - half, color);
        text(middle, capital, words, color);
    }
    void circle(glm::vec2 middle, float radius, const TextColor& color) {
        canvas_->circle(at(middle), radius * unit_, 1.2F, color);
    }
    /// One row of pixels after another: `split` gives the place across where the colour changes.
    template <typename Paint> void rows(float top, float bottom, Paint&& paint) {
        const float step = 1.0F / unit_;
        const int count = static_cast<int>(std::ceil((bottom - top) / step));
        for (int row = 0; row < count; ++row) {
            const float y = top + static_cast<float>(row) * step;
            paint(y, y + step);
        }
    }

private:
    glm::vec2 at(glm::vec2 point) const { return from_ + size_ / 2.0F + point * unit_; }
    static bool clip(glm::vec2& from, glm::vec2& to, glm::vec2 edge) {
        const glm::vec2 way = to - from;
        float first = 0.0F;
        float last = 1.0F;
        for (int axis = 0; axis < 2; ++axis) {
            for (const float side : {-1.0F, 1.0F}) {
                const float room = edge[axis] - side * from[axis];
                const float speed = side * way[axis];
                if (std::abs(speed) < 1e-6F) {
                    if (room < 0.0F) {
                        return false;
                    }
                } else if (speed > 0.0F) {
                    last = std::min(last, room / speed);
                } else {
                    first = std::max(first, room / speed);
                }
            }
        }
        if (first > last) {
            return false;
        }
        to = from + way * last;
        from += way * first;
        return true;
    }

    TextCanvas* canvas_;
    glm::vec2 from_;
    glm::vec2 size_;
    float unit_;
};

std::string heading_text(double heading_rad) {
    const long degrees = (std::lround(glm::degrees(heading_rad)) % 360 + 360) % 360;
    return std::format("{:03}", degrees == 0 ? 360 : degrees);
}

glm::vec2 on_rose(float radius, double angle_rad) {
    return radius * glm::vec2(std::sin(angle_rad), -std::cos(angle_rad));
}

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

void draw_situation(Pen& pen, const CockpitReadings& r) {
    constexpr float kRose = 36.0F;
    const glm::vec2 middle(0.0F, 4.0F);
    double range_mi = 10.0;
    if (r.runway) {
        while (r.runway->distance_m / kMetersPerMile > range_mi && range_mi < 160.0) {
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
    if (r.runway) {
        const double turn = r.runway->bearing_rad - r.heading_rad;
        const auto away = static_cast<float>(r.runway->distance_m / kMetersPerMile / range_mi) * kRose;
        const glm::vec2 place = middle + on_rose(std::min(away, kRose), turn);
        pen.line(middle, place, kCyan, 0.4F);
        for (int i = 0; i < 4; ++i) {
            pen.line(place + on_rose(2.6F, glm::radians(i * 90.0)),
                     place + on_rose(2.6F, glm::radians((i + 1) * 90.0)), kCyan, 0.8F);
        }
        pen.left({-edge + 2.0F, -45.0F}, 3.8F, "RUNWAY", kCyan);
        pen.left({-edge + 2.0F, -39.0F}, 3.8F,
                 std::format("{} {:.1f} NM", heading_text(r.runway->bearing_rad),
                             r.runway->distance_m / kMetersPerMile),
                 kCyan);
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

void draw_engines(Pen& pen, const CockpitReadings& r, int engines) {
    pen.text({0.0F, -45.0F}, 4.6F, engines > 1 ? "ENGINES" : "ENGINE", kGreen);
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
    const float half_bar = pen.half_width() * (engines > 1 ? 0.30F : 0.45F);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const Row& row = rows.at(i);
        const float y = -33.0F + 15.5F * static_cast<float>(i);
        if (engines == 1) { // The name and its value are side by side over the bar.
            pen.left({-half_bar, y + 3.6F}, 3.4F, row.name, kInk);
            pen.right({half_bar, y + 3.2F}, 4.6F, row.value, row.high ? kAmber : kGreen);
        } else {
            pen.text({0.0F, y}, 3.4F, row.name, kInk);
        }
        for (int engine = 0; engine < engines; ++engine) {
            const float middle = engines == 1 ? 0.0F : (engine == 0 ? -0.55F : 0.55F) * pen.half_width();
            const TextColor& color = row.high ? kAmber : kGreen;
            const float value_y = engines == 1 ? y + 4.8F : y;
            if (engines > 1) {
                pen.text({middle, value_y}, 4.6F, row.value, color);
            }
            pen.fill({middle - half_bar, value_y + 4.0F}, {middle + half_bar, value_y + 6.4F}, kBox);
            pen.fill(
                {middle - half_bar, value_y + 4.0F},
                {middle - half_bar + 2.0F * half_bar * static_cast<float>(std::clamp(row.part, 0.0, 1.0)),
                 value_y + 6.4F},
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
    if (r.runway) {
        row(25.0F, "RUNWAY", std::format("{:.1f} NM", r.runway->distance_m / kMetersPerMile));
        row(38.0F, "BEARING", heading_text(r.runway->bearing_rad));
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

void draw_standby(Pen& pen, const CockpitReadings& r) {
    constexpr float kRadius = 44.0F;
    const float apart = pen.half_width() - kRadius - 3.0F;
    // A needle and numbers around a dial. `part` of a turn from the top.
    const auto dial = [&](float x, int marks, double part, const auto& name) {
        const glm::vec2 middle(x, 0.0F);
        pen.circle(middle, kRadius, kDim);
        for (int i = 0; i < marks; ++i) {
            const double angle = 2.0 * std::numbers::pi * i / marks;
            pen.line(middle + on_rose(kRadius, angle), middle + on_rose(kRadius - 5.0F, angle), kInk, 1.4F);
            pen.text(middle + on_rose(kRadius - 11.0F, angle), 6.5F, name(i), kInk);
        }
        const double turn = 2.0 * std::numbers::pi * part;
        pen.line(middle - on_rose(7.0F, turn), middle + on_rose(kRadius - 17.0F, turn), kInk, 2.6F);
    };
    // Hundreds of knots; hundreds of feet with the whole height in digits.
    dial(-apart, 9, std::clamp(r.airspeed_kt / 900.0, 0.0, 0.99), [](int i) { return std::format("{}", i); });
    pen.text({-apart, 16.0F}, 5.5F, "KT", kDim);
    dial(apart, 10, r.altitude_ft / 1000.0 - std::floor(r.altitude_ft / 1000.0),
         [](int i) { return std::format("{}", i); });
    pen.boxed({apart, 15.0F}, {15.0F, 5.5F}, 7.0F, std::format("{}", std::lround(r.altitude_ft / 10.0) * 10),
              kInk);
    // The ball, a row at a time.
    const glm::vec2 up(-std::sin(r.bank_rad), -std::cos(r.bank_rad));
    const auto pitch = static_cast<float>(glm::degrees(r.pitch_rad)) * 0.9F;
    pen.rows(-kRadius, kRadius, [&](float y, float below) {
        const float half = std::sqrt(std::max(kRadius * kRadius - y * y, 0.0F));
        const auto height = [&](float x) { return x * up.x + y * up.y + pitch; };
        const bool left = height(-half) >= 0.0F;
        const bool right = height(half) >= 0.0F;
        const float split =
            left == right ? half : -half + 2.0F * half * height(-half) / (height(-half) - height(half));
        pen.fill({-half, y}, {split, below}, left ? kSky : kEarth);
        pen.fill({split, y}, {half, below}, right ? kSky : kEarth);
    });
    pen.circle({0.0F, 0.0F}, kRadius, kDim);
    for (const float side : {-1.0F, 1.0F}) {
        pen.line({side * 9.0F, 0.0F}, {side * 26.0F, 0.0F}, kAmber, 2.6F);
    }
    pen.fill({-1.5F, -1.5F}, {1.5F, 1.5F}, kAmber);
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
        }
    }
    return canvas.image();
}

} // namespace circuit::game

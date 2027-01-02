#include "game/panel.h"
#include "simulation/geodesy.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <glm/trigonometric.hpp>
#include <string_view>
#include <utility>

namespace circuit::game {
Instruments instruments(const simulation::AircraftState& s, const glm::dvec3& wind_ecef_m_s) {
    const auto p = simulation::geodetic_from_ecef(s.position_ecef_m);
    const simulation::LocalFrame frame(p);
    const auto rotation = frame.local_from_ecef() * s.ecef_from_body;
    const auto nose = rotation * glm::dvec3(0, 0, -1);
    const auto wing = rotation * glm::dvec3(1, 0, 0);
    const auto up = rotation * glm::dvec3(0, 1, 0);
    const auto heading = static_cast<int>(std::round(glm::degrees(std::atan2(nose.x, -nose.z))));
    const auto velocity = frame.vector_to_local(s.velocity_ecef_m_s);
    const auto through_air = velocity - frame.vector_to_local(wind_ecef_m_s);
    return {std::hypot(through_air.x, through_air.z) * 3600 / 1852,
            p.height_m / 0.3048,
            velocity.y * 60 / 0.3048,
            (heading + 360) % 360,
            std::asin(std::clamp(nose.y, -1., 1.)),
            std::atan2(-wing.y, up.y)};
}
namespace {
using Color = std::uint32_t;
constexpr Color kWhite = 0xe8f5fc, kCyan = 0x58dbef, kGreen = 0x64ecad, kAmber = 0xffc35b;
constexpr int kWidth = 640, kHeight = 208;
// Original 3 by 5 kGlyphs, one octal digit per row.
constexpr std::string_view kLetters = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-+ ";
constexpr std::array<int, kLetters.size()> kGlyphs{
    075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717, 025755, 065656, 074447,
    065556, 074647, 074644, 074557, 055755, 072227, 011152, 055655, 044447, 057755, 057775, 075557, 075744,
    075573, 075665, 074717, 072222, 055557, 055552, 055775, 055255, 055222, 071247, 000700, 002720, 0};
struct Canvas {
    core::Image image{kWidth, kHeight,
                      std::vector<std::uint8_t>(static_cast<std::size_t>(kWidth) * kHeight * 4)};
    void box(int x, int y, int w, int h, Color color) {
        for (int row = std::max(y, 0); row < std::min(kHeight, y + h); ++row) {
            for (int col = std::max(x, 0); col < std::min(kWidth, x + w); ++col) {
                auto i = static_cast<std::size_t>(row * kWidth + col) * 4;
                image.rgba[i] = static_cast<std::uint8_t>(color >> 16);
                image.rgba[i + 1] = static_cast<std::uint8_t>(color >> 8);
                image.rgba[i + 2] = static_cast<std::uint8_t>(color);
                image.rgba[i + 3] = 255;
            }
        }
    }
    void label(int x, int y, std::string_view text, int scale, Color color) {
        for (char ch : text) {
            const auto index = kLetters.find(ch);
            if (index != kLetters.npos) {
                for (int bit = 0; bit < 15; ++bit)
                    if ((kGlyphs[index] & (1 << (14 - bit))) != 0)
                        box(x + bit % 3 * scale, y + bit / 3 * scale, scale, scale, color);
            }
            x += 4 * scale;
        }
    }
};
} // namespace
core::Image instrument_panel(const simulation::AircraftState& s, const glm::dvec3& wind_ecef_m_s) {
    const auto d = instruments(s, wind_ecef_m_s);
    Canvas c;
    c.box(0, 0, kWidth, kHeight, 0x09121c);
    c.label(16, 12, "CIRCUIT   FLIGHT", 2, kCyan);
    c.label(284, 10, std::format("HDG {:03}", d.heading_deg), 3, kWhite);
    c.label(554, 12, s.on_ground ? "GROUND" : "AIR", 2, kGreen);
    c.box(12, 32, 616, 1, 0x385462);
    c.label(16, 48, "GS  KT", 2, kCyan);
    c.label(16, 66, std::format("{:.0f}", d.speed_kt), 6, kWhite);
    c.label(16, 116, "THR  PCT", 2, kCyan);
    c.label(16, 135, std::format("{:.0f}", 100 * s.throttle), 4, kGreen);
    c.box(16, 164, 134, 4, 0x304551);
    c.box(16, 164, static_cast<int>(134 * s.throttle), 4, kGreen);
    c.label(482, 48, "ALT  FT", 2, kCyan);
    c.label(482, 66, std::format("{:.0f}", d.altitude_ft), 5, kWhite);
    c.label(482, 116, "VS  FPM", 2, kCyan);
    c.label(482, 135, std::format("{:+.0f}", d.climb_fpm), 4, kWhite);
    const double co = std::cos(d.bank_rad), si = std::sin(d.bank_rad);
    for (int y = -65; y <= 65; ++y)
        for (int x = -133; x <= 133; ++x) {
            const double v = y * co + x * si - 3 * glm::degrees(d.pitch_rad);
            const double lateral = std::abs(x * co - y * si);
            Color color = v > 0 ? 0x83503c : 0x196399;
            if (std::abs(v) < 1 || (std::abs(std::remainder(v, 30.0)) < 0.8 && lateral < 34 && lateral > 8))
                color = kWhite;
            c.box(320 + x, 104 + y, 1, 1, color);
        }
    for (int x : {264, 343})
        c.box(x, 103, 34, 4, kAmber);
    c.box(317, 102, 6, 6, kAmber);
    c.box(12, 177, 616, 1, 0x385462);
    c.label(16, 187, std::format("FUEL {:.0f} KG", s.fuel_kg), 2, kWhite);
    c.label(276, 187,
            s.gear_extension == 1   ? "GEAR DOWN"
            : s.gear_extension == 0 ? "GEAR UP"
                                    : "GEAR TRANSIT",
            2, s.gear_extension == 1 ? kGreen : kAmber);
    c.label(482, 187, "H  HIDE", 2, kCyan);
    return std::move(c.image);
}
} // namespace circuit::game

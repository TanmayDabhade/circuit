#include "game/cockpit_displays.h"

#include "game/cockpit_layout.h"
#include "game/cockpit_panels.h"
#include "game/text_canvas.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace circuit::game {
namespace {

constexpr TextColor kInk{0.0F, 0.0F, 0.0F, 1.0F};
constexpr TextColor kGreen{0.35F, 1.0F, 0.45F, 1.0F};
constexpr TextColor kDimGreen{0.20F, 0.55F, 0.26F, 1.0F};
constexpr TextColor kCyan{0.35F, 0.85F, 0.95F, 1.0F};
constexpr TextColor kInkWhite{0.85F, 0.86F, 0.82F, 1.0F};
constexpr TextColor kHudGreen{0.30F, 1.0F, 0.42F, 0.95F};

constexpr glm::uvec2 kSheetPx{768, 584};

/// One display: where it is on the drawing of the cockpit and on the sheet.
struct Face {
    Surface surface;
    glm::dvec2 from_px;
    glm::dvec2 to_px;
    glm::vec2 sheet_from;
    glm::vec2 sheet_size;
    double height_m; ///< Above the surface.
};
enum FaceIndex : std::size_t { kLeftMfd, kRightMfd, kDed, kPfd, kAoa, kClimb, kAltitude, kFlow, kFuel };
constexpr std::array<Face, 9> kFaces = {{
    {Surface::kMain, {1497, 1242}, {1790, 1535}, {0, 0}, {384, 384}, 0.0035},
    {Surface::kMain, {2425, 1242}, {2718, 1535}, {384, 0}, {384, 384}, 0.0035},
    {Surface::kMain, {2371, 931}, {2602, 1012}, {0, 384}, {320, 112}, 0.0035},
    {Surface::kRightAux, {2887, 2045}, {3117, 2125}, {320, 384}, {320, 112}, 0.0035},
    {Surface::kPedestal, {1917, 1680}, {1960, 1815}, {640, 384}, {64, 200}, 0.0032},
    {Surface::kPedestal, {2268, 1680}, {2313, 1815}, {704, 384}, {64, 200}, 0.0032},
    {Surface::kPedestal, {2176, 1500}, {2266, 1528}, {0, 496}, {128, 40}, 0.0062},
    {Surface::kMain, {2632, 1121}, {2704, 1143}, {128, 496}, {128, 40}, 0.0028},
    {Surface::kRightAux, {3088, 1920}, {3150, 1938}, {256, 496}, {128, 40}, 0.0031},
}};

void centered(TextCanvas& canvas, glm::vec2 middle, float capital, std::string_view text,
              const TextColor& color) {
    canvas.write(middle - glm::vec2(text_width_px(text, capital), capital) / 2.0F, capital, text, color);
}

glm::vec2 on_circle(glm::vec2 middle, float radius, double angle_rad) {
    return middle + radius * glm::vec2(std::sin(angle_rad), -std::cos(angle_rad));
}

void draw_formats(TextCanvas& canvas, glm::vec2 from, std::string_view selected) {
    constexpr std::array<std::string_view, 5> kLabels = {"SWAP", "FCR", "HSD", "SMS", "DCLT"};
    for (std::size_t i = 0; i < kLabels.size(); ++i) {
        const glm::vec2 middle = from + glm::vec2(70.0F + 61.0F * static_cast<float>(i), 368.0F);
        if (kLabels.at(i) == selected) {
            canvas.fill(middle - glm::vec2(27.0F, 12.0F), middle + glm::vec2(27.0F, 12.0F), kGreen);
        }
        centered(canvas, middle, 14.0F, kLabels.at(i), kLabels.at(i) == selected ? kInk : kGreen);
    }
}

/// The inventory of the stores management set: stations as they are seen from behind, tips at the bottom.
void draw_stores(TextCanvas& canvas, glm::vec2 from, const CockpitReadings& r) {
    using aircraft::Station;
    centered(canvas, from + glm::vec2(70.0F, 26.0F), 14.0F, "SMS", kGreen);
    centered(canvas, from + glm::vec2(131.0F, 26.0F), 14.0F, "INV", kGreen);
    centered(canvas, from + glm::vec2(314.0F, 26.0F), 14.0F, r.loadout.category_three() ? "CAT III" : "CAT I",
             kGreen);
    centered(canvas, from + glm::vec2(192.0F, 26.0F), 14.0F, r.armed ? "ARM" : "SAFE", kGreen);
    const auto entry = [&](Station station, glm::vec2 middle) {
        const aircraft::StoreFit& fit = r.loadout.at(station);
        const bool empty = r.loadout.remaining(station) == 0;
        centered(canvas, middle, 13.0F,
                 empty ? "-----" : std::format("{} {}", r.loadout.remaining(station), fit.type->name),
                 empty ? kDimGreen : kGreen);
        if (!fit.rack.empty()) {
            centered(canvas, middle + glm::vec2(0.0F, 18.0F), 11.0F, std::format("1 {}", fit.rack),
                     kDimGreen);
        }
    };
    entry(Station::k5, from + glm::vec2(192.0F, 62.0F));
    entry(Station::k5L, from + glm::vec2(80.0F, 88.0F));
    entry(Station::k5R, from + glm::vec2(304.0F, 88.0F));
    constexpr std::array<std::pair<Station, Station>, 4> kPairs = {{{Station::k4, Station::k6},
                                                                    {Station::k3, Station::k7},
                                                                    {Station::k2, Station::k8},
                                                                    {Station::k1, Station::k9}}};
    for (std::size_t i = 0; i < kPairs.size(); ++i) {
        const float y = 134.0F + 47.0F * static_cast<float>(i);
        entry(kPairs.at(i).first, from + glm::vec2(80.0F, y));
        entry(kPairs.at(i).second, from + glm::vec2(304.0F, y));
        canvas.line(from + glm::vec2(155.0F, y), from + glm::vec2(229.0F, y), 1.5F, kDimGreen);
        centered(canvas, from + glm::vec2(192.0F, y - 13.0F), 12.0F,
                 std::format("{}   {}", r.loadout.name_of(kPairs.at(i).first),
                             r.loadout.name_of(kPairs.at(i).second)),
                 kDimGreen);
    }
    centered(canvas, from + glm::vec2(192.0F, 334.0F), 14.0F,
             std::format("GW {:.0f} LB", std::round(r.gross_weight_lb / 100.0) * 100.0), kCyan);
}

void draw_rings(TextCanvas& canvas, glm::vec2 from) {
    const glm::vec2 middle = from + glm::vec2(192.0F, 215.0F);
    for (const float radius : {45.0F, 90.0F, 135.0F}) {
        for (int i = 0; i < 36; ++i) {
            canvas.line(on_circle(middle, radius, glm::radians(i * 10.0)),
                        on_circle(middle, radius, glm::radians((i + 1) * 10.0)), 1.5F, kDimGreen);
        }
    }
}

/// The horizontal situation display shows steerpoints as circles, joined by lines, with the range of its
/// outer ring at the left edge.
void draw_route(TextCanvas& canvas, glm::vec2 from, const CockpitReadings& r) {
    constexpr float kOuterPx = 135.0F;
    const auto next = steering(r);
    if (!next) {
        return;
    }
    const glm::vec2 middle = from + glm::vec2(192.0F, 215.0F);
    double range_mi = 15.0;
    while (next->distance_m / 1852.0 > 0.75 * range_mi && range_mi < 240.0) {
        range_mi *= 2.0;
    }
    const auto place = [&](double bearing_rad, double distance_m) {
        return on_circle(glm::vec2(0.0F), static_cast<float>(distance_m / 1852.0 / range_mi) * kOuterPx,
                         bearing_rad - r.heading_rad);
    };
    glm::vec2 before(0.0F);
    const auto leg = [&](const SteerPoint& point, bool active) {
        const glm::vec2 to = place(point.bearing_rad, point.distance_m);
        if (const auto shown = inside_circle(before, to, kOuterPx)) {
            canvas.line(middle + shown->first, middle + shown->second, active ? 2.5F : 1.5F, kInkWhite);
        }
        if (glm::length(to) < kOuterPx) {
            canvas.circle(middle + to, 6.0F, 2.0F, kInkWhite);
        }
        before = to;
    };
    if (r.route.empty()) {
        leg(*next, true);
    }
    for (std::size_t i = r.next_point; i < r.route.size(); ++i) {
        leg(r.route[i], i == r.next_point);
    }
    canvas.write(from + glm::vec2(14.0F, 100.0F), 15.0F, std::format("{:.0f}", range_mi), kGreen);
    canvas.write(from + glm::vec2(14.0F, 306.0F), 13.0F, next->name, kInkWhite);
    const long bearing = std::lround(glm::degrees(next->bearing_rad) + 360.0) % 360;
    canvas.write(from + glm::vec2(14.0F, 326.0F), 13.0F,
                 std::format("{:03}/{:.1f}", bearing == 0 ? 360 : bearing, next->distance_m / 1852.0),
                 kInkWhite);
}

void draw_situation(TextCanvas& canvas, glm::vec2 from, const CockpitReadings& r) {
    const glm::vec2 middle = from + glm::vec2(192.0F, 215.0F);
    constexpr std::array<std::string_view, 4> kNames = {"N", "E", "S", "W"};
    for (std::size_t i = 0; i < 4; ++i) {
        const double angle = glm::radians(90.0 * static_cast<double>(i)) - r.heading_rad;
        centered(canvas, on_circle(middle, 90.0F, angle), 15.0F, kNames.at(i), kGreen);
    }
    draw_route(canvas, from, r);
    canvas.line(middle + glm::vec2(0.0F, -14.0F), middle + glm::vec2(0.0F, 14.0F), 2.0F, kCyan);
    canvas.line(middle + glm::vec2(-12.0F, 0.0F), middle + glm::vec2(12.0F, 0.0F), 2.0F, kCyan);
    canvas.line(middle + glm::vec2(-5.0F, 11.0F), middle + glm::vec2(5.0F, 11.0F), 2.0F, kCyan);
    const long heading = std::lround(glm::degrees(r.heading_rad) + 360.0) % 360;
    centered(canvas, from + glm::vec2(192.0F, 58.0F), 18.0F,
             std::format("{:03}", heading == 0 ? 360 : heading), kGreen);
    centered(canvas, from + glm::vec2(50.0F, 26.0F), 14.0F, "DEP", kGreen);
    centered(canvas, from + glm::vec2(110.0F, 26.0F), 14.0F, "DCPL", kGreen);
    centered(canvas, from + glm::vec2(180.0F, 26.0F), 14.0F, "NORM", kGreen);
}

void draw_text_displays(TextCanvas& canvas, const CockpitReadings& r, double local_time_h) {
    // Data entry display: five lines of 24 characters.
    const glm::vec2 ded = kFaces[kDed].sheet_from;
    const auto seconds = static_cast<long>(local_time_h * 3600.0) % 86'400;
    const std::array<std::string, 5> lines = {
        std::format("UHF  305.00  STPT {:2}", r.next_point + 1), "",
        " VHF  1    " + std::format("{:02}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60), "",
        "M 34C  7000 MAN  T  1X"};
    for (std::size_t i = 0; i < lines.size(); ++i) {
        canvas.write(ded + glm::vec2(10.0F, 10.0F + 20.0F * static_cast<float>(i)), 14.0F, lines.at(i),
                     kGreen);
    }
    const glm::vec2 pfd = kFaces[kPfd].sheet_from;
    if (r.engine_rpm_percent <= 0.0) {
        centered(canvas, pfd + glm::vec2(160.0F, 56.0F), 14.0F, "ENG FLAMEOUT", kGreen);
    } else {
        centered(canvas, pfd + glm::vec2(160.0F, 56.0F), 14.0F, "NO FAULTS", kGreen);
    }
}

/// A tape behind a window: `per_px` of the value on each pixel, larger values higher.
void draw_tape(TextCanvas& canvas, FaceIndex face, double value, double per_px, double tick, int labelled,
               double label_divisor) {
    const glm::vec2 from = kFaces.at(face).sheet_from;
    const glm::vec2 size = kFaces.at(face).sheet_size;
    canvas.fill(from, from + size, {0.03F, 0.03F, 0.03F, 1.0F});
    const double half = size.y / 2.0 * per_px;
    for (auto i = static_cast<int>(std::ceil((value - half) / tick)); i * tick <= value + half; ++i) {
        const double at = i * tick;
        const float y = from.y + size.y / 2.0F - static_cast<float>((at - value) / per_px);
        const bool label = i % labelled == 0;
        canvas.fill({from.x, std::max(y - 1.0F, from.y)},
                    {from.x + size.x * (label ? 0.28F : 0.2F), std::min(y + 1.0F, from.y + size.y)},
                    kInkWhite);
        if (label && y > from.y + 11.0F && y < from.y + size.y - 11.0F) {
            centered(canvas, {from.x + size.x * 0.64F, y}, 16.0F,
                     std::format("{:g}", std::abs(at) / label_divisor), kInkWhite);
        }
    }
    const float middle = from.y + size.y / 2.0F;
    canvas.fill({from.x, middle - 1.5F}, {from.x + size.x, middle + 1.5F}, {1.0F, 0.72F, 0.1F, 1.0F});
}

void draw_counter(TextCanvas& canvas, FaceIndex face, long value) {
    const glm::vec2 from = kFaces.at(face).sheet_from;
    const std::string digits = std::format("{:05}", std::clamp(value, 0L, 99'999L));
    for (std::size_t i = 0; i < digits.size(); ++i) {
        const glm::vec2 left = from + glm::vec2(4.0F + 24.0F * static_cast<float>(i), 3.0F);
        canvas.fill(left, left + glm::vec2(22.0F, 34.0F), {0.09F, 0.09F, 0.09F, 1.0F});
        centered(canvas, left + glm::vec2(11.0F, 17.0F), 24.0F, std::string_view(digits).substr(i, 1),
                 kInkWhite);
    }
}

// ---- Head-up display -----------------------------------------------------------------------------------

/// The glass of the F-16C gets 560 by 510 pixels, a larger one more.
glm::uvec2 hud_px(const HudGlass& glass) {
    return glm::uvec2(glm::round(glm::dvec2(glass.half_width_m, glass.half_height_m) *
                                 glm::dvec2(560.0 / 0.158, 510.0 / 0.144) * 2.0 * glass.nearness));
}

/// Draws with directions in body axes instead of pixels.
class HudPen {
public:
    HudPen(const glm::dvec3& eye, const HudGlass& glass, const glm::dmat3& body_from_view)
        : eye_(eye), glass_(glass), body_from_view_(body_from_view), canvas_(hud_px(glass)) {}

    glm::vec2 at(const glm::dvec3& direction) const { return on_head_up_display(eye_, direction, glass_); }
    /// Degrees right of and above the nose, or the middle of what the pilot looks at.
    glm::vec2 fixed(double right_deg, double up_deg) const {
        const double right = glm::radians(right_deg);
        const double up = glm::radians(up_deg);
        return at(body_from_view_ *
                  glm::dvec3(std::sin(right) * std::cos(up), std::sin(up), -std::cos(right) * std::cos(up)));
    }
    void line(glm::vec2 from, glm::vec2 to) { canvas_.line(from, to, kLinePx, kHudGreen); }
    void text(glm::vec2 middle, float capital, std::string_view text) {
        if (middle.x > -100.0F && middle.y > -100.0F && middle.x < 1000.0F && middle.y < 1000.0F) {
            centered(canvas_, middle, capital, text, kHudGreen);
        }
    }
    core::Image take() const {
        core::Image image = canvas_.image();
        // Glass is green too, only invisible: smaller copies of the picture mix neighbouring pixels.
        for (std::size_t i = 0; i < image.rgba.size(); i += 4) {
            if (image.rgba[i + 3] == 0) {
                image.rgba[i] = 77;
                image.rgba[i + 1] = 255;
                image.rgba[i + 2] = 107;
            }
        }
        return image;
    }

private:
    static constexpr float kLinePx = 2.0F;
    glm::dvec3 eye_;
    HudGlass glass_;
    glm::dmat3 body_from_view_;
    TextCanvas canvas_;
};

constexpr float kHudCapitalPx = 17.0F;
constexpr double kLooksAheadDeg = 15.0;

} // namespace

void add_picture(core::MeshData& mesh, const std::array<glm::dvec3, 4>& corners, glm::vec2 uv_from,
                 glm::vec2 uv_to) {
    const auto first = static_cast<std::uint32_t>(mesh.positions.size());
    const glm::dvec3 normal = glm::normalize(glm::cross(corners[3] - corners[0], corners[1] - corners[0]));
    const std::array<glm::vec2, 4> uvs = {uv_from, {uv_to.x, uv_from.y}, uv_to, {uv_from.x, uv_to.y}};
    for (std::size_t i = 0; i < 4; ++i) {
        mesh.positions.emplace_back(corners.at(i));
        mesh.normals.emplace_back(normal);
        mesh.uvs.push_back(uvs.at(i));
    }
    for (const std::uint32_t index : {0U, 3U, 2U, 0U, 2U, 1U}) {
        mesh.indices.push_back(first + index);
    }
}

core::Image cockpit_displays(const CockpitReadings& readings, double local_time_h) {
    // What never changes is drawn once: that is most of the pixels.
    static const TextCanvas empty_sheet = [] {
        TextCanvas canvas(kSheetPx);
        canvas.fill({0.0F, 0.0F}, glm::vec2(kSheetPx), {0.012F, 0.02F, 0.015F, 1.0F});
        draw_formats(canvas, kFaces[kLeftMfd].sheet_from, "SMS");
        draw_formats(canvas, kFaces[kRightMfd].sheet_from, "HSD");
        draw_rings(canvas, kFaces[kRightMfd].sheet_from);
        return canvas;
    }();
    TextCanvas canvas = empty_sheet;
    draw_stores(canvas, kFaces[kLeftMfd].sheet_from, readings);
    draw_situation(canvas, kFaces[kRightMfd].sheet_from, readings);
    draw_text_displays(canvas, readings, local_time_h);
    draw_tape(canvas, kAoa, std::clamp(readings.angle_of_attack_deg, -32.0, 32.0), 0.06, 1.0, 5, 1.0);
    draw_tape(canvas, kClimb, std::clamp(readings.climb_fpm, -6000.0, 6000.0), 15.0, 100.0, 5, 1000.0);
    draw_counter(canvas, kAltitude, std::lround(readings.altitude_ft / 20.0) * 20);
    draw_counter(canvas, kFlow, std::lround(readings.fuel_flow_pph / 100.0) * 100);
    draw_counter(canvas, kFuel, std::lround(readings.fuel_lb / 100.0) * 100);
    return canvas.image();
}

core::MeshData cockpit_display_faces() {
    core::MeshData mesh;
    for (const Face& face : kFaces) {
        const glm::dmat4 body = body_from_surface(face.surface);
        const glm::dvec2 a = from_drawing(face.surface, face.from_px.x, face.from_px.y);
        const glm::dvec2 b = from_drawing(face.surface, face.to_px.x, face.to_px.y);
        const auto placed = [&](double x, double y) {
            return glm::dvec3(body * glm::dvec4(x, y, face.height_m, 1.0));
        };
        add_picture(mesh, {placed(a.x, a.y), placed(b.x, a.y), placed(b.x, b.y), placed(a.x, b.y)},
                    face.sheet_from / glm::vec2(kSheetPx),
                    (face.sheet_from + face.sheet_size) / glm::vec2(kSheetPx));
    }
    return mesh;
}

glm::dvec2 on_head_up_display(const glm::dvec3& eye_body_m, const glm::dvec3& direction,
                              const HudGlass& glass) {
    const glm::dvec3 normal = glm::cross(glass.right, glass.up);
    const double towards = glm::dot(direction, normal);
    const double distance = glm::dot(glass.center - eye_body_m, normal) / towards;
    if (towards >= 0.0 || distance <= 0.0) {
        return glm::dvec2(-1e5); // Behind the eye.
    }
    const glm::dvec3 hit = eye_body_m + direction * distance - glass.center;
    const glm::dvec2 part(glm::dot(hit, glass.right) / glass.half_width_m,
                          -glm::dot(hit, glass.up) / glass.half_height_m);
    return glm::clamp((part + 1.0) / 2.0 * glm::dvec2(hud_px(glass)), glm::dvec2(-1e5), glm::dvec2(1e5));
}

HudGlass helmet_glass(const glm::dvec3& eye_body_m) {
    // 21 by 15 degrees of view, from a little above the nose to below it. Nearer than anything in a cockpit.
    return {eye_body_m + glm::dvec3(0.0, -0.013, -0.25),
            {1.0, 0.0, 0.0},
            {0.0, 1.0, 0.0},
            0.046,
            0.034,
            0.67 / 0.25};
}

glm::dmat4 helmet_motion(const glm::dmat4& body_from_eye, const glm::dvec3& rest_eye_body_m) {
    const glm::dmat4 view(glm::dmat3{body_from_eye});
    const bool ahead = view[2].z > std::cos(glm::radians(kLooksAheadDeg));
    return glm::translate(glm::dmat4(1.0), glm::dvec3(body_from_eye[3])) * (ahead ? glm::dmat4(1.0) : view) *
           glm::translate(glm::dmat4(1.0), -rest_eye_body_m);
}

bool helmet_shows(const glm::dmat4& body_from_eye) {
    constexpr double kInstrumentsDeg = 22.0; // Below the nose, where the panel begins to fill the view.
    return body_from_eye[2].y < std::sin(glm::radians(kInstrumentsDeg));
}

HudGlass moved(const HudGlass& glass, const glm::dmat4& by) {
    HudGlass there = glass;
    there.center = glm::dvec3(by * glm::dvec4(glass.center, 1.0));
    there.right = glm::dmat3(by) * glass.right;
    there.up = glm::dmat3(by) * glass.up;
    return there;
}

core::Image head_up_display(const CockpitReadings& r, const glm::dvec3& eye_body_m, const HudGlass& glass,
                            const glm::dmat3& body_from_view) {
    HudPen pen(eye_body_m, glass, body_from_view);
    const glm::dvec3 ahead = -body_from_view[2];
    // World directions in body axes: heading, then pitch, then bank.
    const auto body = [&](const glm::dvec3& local) { // x right of the nose's heading, y up, -z ahead.
        const double cp = std::cos(r.pitch_rad);
        const double sp = std::sin(r.pitch_rad);
        const double cb = std::cos(r.bank_rad);
        const double sb = std::sin(r.bank_rad);
        const glm::dvec3 pitched(local.x, cp * local.y + sp * local.z, -sp * local.y + cp * local.z);
        return glm::dvec3(cb * pitched.x - sb * pitched.y, sb * pitched.x + cb * pitched.y, pitched.z);
    };
    const auto world = [&](double right_rad, double up_rad) {
        return glm::dvec3(std::sin(right_rad) * std::cos(up_rad), std::sin(up_rad),
                          -std::cos(right_rad) * std::cos(up_rad));
    };

    // Flight path marker. Below walking pace the direction means nothing.
    const double speed = glm::length(r.velocity_body_m_s);
    const glm::dvec3 path =
        speed > 15.0 ? r.velocity_body_m_s / speed : body(world(0.0, r.pitch_rad)); // The nose itself.
    const glm::dvec3 path_world(glm::dot(path, body({1.0, 0.0, 0.0})), glm::dot(path, body({0.0, 1.0, 0.0})),
                                glm::dot(path, body({0.0, 0.0, 1.0})));
    const double path_right = std::atan2(path_world.x, -path_world.z);
    const glm::vec2 marker = pen.at(path);
    constexpr float kMarkerPx = 8.0F;
    for (int i = 0; i < 12; ++i) {
        pen.line(on_circle(marker, kMarkerPx, glm::radians(i * 30.0)),
                 on_circle(marker, kMarkerPx, glm::radians((i + 1) * 30.0)));
    }
    pen.line(marker + glm::vec2(kMarkerPx, 0.0F), marker + glm::vec2(22.0F, 0.0F));
    pen.line(marker - glm::vec2(kMarkerPx, 0.0F), marker - glm::vec2(22.0F, 0.0F));
    pen.line(marker - glm::vec2(0.0F, kMarkerPx), marker - glm::vec2(0.0F, 18.0F));

    const bool landing = r.runway && !r.on_ground;
    if (landing) {
        // A diamond on the place where the wheels should touch.
        const glm::vec2 place = pen.at(r.runway->direction_body);
        constexpr float kDiamondPx = 11.0F;
        const std::array<glm::vec2, 4> tips{
            {{0.0F, -kDiamondPx}, {kDiamondPx, 0.0F}, {0.0F, kDiamondPx}, {-kDiamondPx, 0.0F}}};
        for (std::size_t i = 0; i < tips.size(); ++i) {
            pen.line(place + tips[i], place + tips[(i + 1) % tips.size()]);
        }
        // Bars of the landing system around the flight path marker. Fly towards them. Broken and in the
        // middle without a signal.
        if (r.runway->line_received) {
            constexpr float kBarPx = 46.0F;
            constexpr float kFullPx = 60.0F;
            const auto bar = [&](glm::vec2 along, glm::vec2 aside, double deflection, bool received) {
                const glm::vec2 middle =
                    marker +
                    aside *
                        (received ? static_cast<float>(std::clamp(deflection, -1.0, 1.0)) * kFullPx : 0.0F);
                if (received) {
                    pen.line(middle - along * kBarPx, middle + along * kBarPx);
                    return;
                }
                for (const float at : {-1.0F, -0.4F, 0.2F, 0.8F}) {
                    pen.line(middle + along * (at * kBarPx), middle + along * ((at + 0.2F) * kBarPx));
                }
            };
            bar({0.0F, 1.0F}, {1.0F, 0.0F}, -r.runway->right_of_line_rad / r.runway->full_line_rad, true);
            bar({1.0F, 0.0F}, {0.0F, 1.0F}, r.runway->above_path_rad / r.runway->full_path_rad,
                r.runway->path_received);
        }
    }

    // Pitch ladder, 5 degrees apart: solid above the horizon, dashed below.
    for (int up = -90; up <= 90; up += 5) {
        const glm::dvec3 middle = world(path_right, glm::radians(static_cast<double>(up)));
        if (glm::dot(body(middle), ahead) < 0.95) {
            continue; // Far outside the glass.
        }
        const glm::dvec3 across = body({std::cos(path_right), 0.0, std::sin(path_right)});
        const auto point = [&](double side_deg) {
            const double side = glm::radians(side_deg);
            return pen.at(body(middle) * std::cos(side) + across * std::sin(side));
        };
        for (const double side : {-1.0, 1.0}) {
            const double inner = 1.1;
            const double outer = up == 0 ? 6.0 : 3.0;
            if (up >= 0) {
                pen.line(point(side * inner), point(side * outer));
            } else {
                for (int dash = 0; dash < 3; ++dash) {
                    const double from = inner + (outer - inner) * dash / 3.0;
                    pen.line(point(side * from), point(side * (from + (outer - inner) / 5.0)));
                }
            }
            if (up != 0) { // The ends point to the horizon.
                const glm::vec2 end = point(side * outer);
                const glm::vec2 next =
                    pen.at(body(world(path_right, glm::radians(up - (up > 0 ? 0.4 : -0.4)))));
                const glm::vec2 here = point(0.0);
                pen.line(end, end + (next - here));
                pen.text(point(side * (outer + 0.55)), 13.0F, std::format("{}", std::abs(up)));
            }
        }
    }

    if (-ahead.z <=
        std::cos(glm::radians(kLooksAheadDeg))) { // The horizon where the pilot looks, far from the ladder.
        const double azimuth_rad =
            std::atan2(glm::dot(ahead, body({1.0, 0.0, 0.0})), glm::dot(ahead, body({0.0, 0.0, -1.0})));
        for (int right = -10; right < 10; ++right) {
            pen.line(pen.at(body(world(azimuth_rad + glm::radians(static_cast<double>(right)), 0.0))),
                     pen.at(body(world(azimuth_rad + glm::radians(right + 1.0), 0.0))));
        }
    }

    // Fixed to the glass: aiming cross, speed, altitude, load factor, Mach number, heading.
    const glm::vec2 nose = pen.fixed(0.0, 0.0);
    for (const glm::vec2& arm : {glm::vec2(1.0F, 0.0F), glm::vec2(0.0F, 1.0F)}) {
        pen.line(nose + arm * 5.0F, nose + arm * 12.0F);
        pen.line(nose - arm * 5.0F, nose - arm * 12.0F);
    }
    const auto boxed = [&](glm::vec2 middle, float half, std::string_view text) {
        const glm::vec2 corner(half, kHudCapitalPx * 0.9F);
        pen.line(middle - corner, middle + glm::vec2(corner.x, -corner.y));
        pen.line(middle + corner, middle + glm::vec2(-corner.x, corner.y));
        pen.line(middle - corner, middle + glm::vec2(-corner.x, corner.y));
        pen.line(middle + corner, middle + glm::vec2(corner.x, -corner.y));
        pen.text(middle, kHudCapitalPx, text);
    };
    boxed(pen.fixed(-5.0, -3.6), 26.0F, std::format("{}", std::lround(r.airspeed_kt)));
    const long altitude = std::lround(r.altitude_ft / 10.0) * 10;
    boxed(pen.fixed(4.9, -3.6), 34.0F,
          std::abs(altitude) < 1000 ? std::format("{}", altitude)
                                    : std::format("{},{:03}", altitude / 1000, std::abs(altitude) % 1000));
    pen.text(pen.fixed(-5.0, 0.2), kHudCapitalPx, std::format("{:.1f}", r.load_factor));
    pen.text(pen.fixed(-5.0, -5.6), kHudCapitalPx, std::format("{:.2f}", r.mach));
    pen.text(pen.fixed(-5.0, -6.4), kHudCapitalPx, landing && r.runway->line_received ? "ILS" : "NAV");
    const auto next = r.on_ground ? std::nullopt : steering(r);
    if (next) { // Nautical miles to the next point or the threshold.
        pen.text(pen.fixed(4.9, -5.6), kHudCapitalPx, std::format("{:.1f}", next->distance_m / 1852.0));
        if (!r.route.empty()) {
            pen.text(pen.fixed(4.9, -6.4), kHudCapitalPx, next->name);
        }
    }

    const double heading_deg = glm::degrees(r.heading_rad);
    constexpr double kTapeScale = 0.28; ///< Degrees on the glass for each degree of heading.
    constexpr double kTapeUpDeg = -7.6;
    for (auto i = static_cast<int>(std::ceil((heading_deg - 11.0) / 5.0)); i * 5.0 <= heading_deg + 11.0;
         ++i) {
        const double right = (i * 5.0 - heading_deg) * kTapeScale;
        const glm::vec2 top = pen.fixed(right, kTapeUpDeg);
        pen.line(top, top + glm::vec2(0.0F, i % 2 == 0 ? 10.0F : 6.0F));
        if (i % 2 == 0) {
            pen.text(top + glm::vec2(0.0F, 21.0F), 14.0F, std::format("{:02}", ((i / 2) % 36 + 36) % 36));
        }
    }
    if (next) { // A caret under the tape towards it, at the tape's end if it is farther round.
        const double turn_deg =
            glm::degrees(std::remainder(next->bearing_rad - r.heading_rad, glm::radians(360.0)));
        const glm::vec2 tip = pen.fixed(std::clamp(turn_deg, -11.0, 11.0) * kTapeScale, kTapeUpDeg);
        pen.line(tip, tip + glm::vec2(-7.0F, -10.0F));
        pen.line(tip, tip + glm::vec2(7.0F, -10.0F));
    }
    const glm::vec2 index = pen.fixed(0.0, kTapeUpDeg);
    pen.line(index, index - glm::vec2(0.0F, 10.0F));

    // Angle of attack bracket with the gear out: 11 degrees at its top, 15 at its bottom.
    if (r.gear_extension > 0.0 && !r.on_ground) {
        const auto pixels_per_deg =
            static_cast<float>(glm::distance(pen.fixed(0.0, 0.0), pen.fixed(0.0, -1.0)));
        const glm::vec2 left = marker - glm::vec2(34.0F, 0.0F);
        const float top = -(static_cast<float>(r.angle_of_attack_deg) - 11.0F) * pixels_per_deg;
        const float bottom = top + 4.0F * pixels_per_deg;
        const float middle = (top + bottom) / 2.0F;
        pen.line(left + glm::vec2(0.0F, top), left + glm::vec2(0.0F, bottom));
        for (const float y : {top, middle, bottom}) {
            pen.line(left + glm::vec2(0.0F, y), left + glm::vec2(7.0F, y));
        }
    }
    return pen.take();
}

core::MeshData head_up_display_face(const HudGlass& glass) {
    const glm::dvec3 x = glass.right * glass.half_width_m;
    const glm::dvec3 y = glass.up * glass.half_height_m;
    core::MeshData mesh;
    add_picture(mesh,
                {glass.center - x + y, glass.center + x + y, glass.center + x - y, glass.center - x - y},
                {0.0F, 0.0F}, {1.0F, 1.0F});
    return mesh;
}

} // namespace circuit::game

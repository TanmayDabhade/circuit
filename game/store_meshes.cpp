#include "game/store_meshes.h"

#include "game/solid_builder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <string_view>
#include <vector>

namespace circuit::game {
namespace {

using aircraft::Mounting;

constexpr Paint kGhost{0.20, 0.22, 0.235};
constexpr Paint kMissileGray{0.29, 0.305, 0.315};
constexpr Paint kOlive{0.095, 0.103, 0.062};
constexpr Paint kSteel{0.16, 0.165, 0.17};
constexpr Paint kDark{0.03, 0.03, 0.035};
constexpr Paint kGlass{0.05, 0.075, 0.09};
constexpr Paint kYellow{0.70, 0.48, 0.03};
constexpr Paint kBrown{0.16, 0.07, 0.03};
constexpr Paint kWhite{0.48, 0.48, 0.465};

/// Four or fewer flat fins around the body. Lengths from the nose and from the axis, in metres.
struct Fins {
    double root_from = 0.0;
    double root_to = 0.0;
    double tip_from = 0.0;
    double tip_to = 0.0;
    double half_span = 0.0;
    int count = 4;
    double first_deg = 45.0; ///< From the right, counter-clockwise seen from behind.
    Paint paint;
};
struct Band {
    double from = 0.0;
    double to = 0.0;
    Paint paint;
};
struct Shape {
    std::string_view name;
    double length = 0.0;
    double radius = 0.0;
    std::vector<glm::dvec2> profile; ///< Distance from the nose, radius.
    Paint paint;
    std::vector<Fins> fins;
    std::vector<Band> bands;
};

/// A pointed nose of `nose` metres, a straight body, and a tail that narrows to `tail_radius`.
std::vector<glm::dvec2> body(double length, double radius, double nose, double tip_radius, double tail,
                             double tail_radius) {
    std::vector<glm::dvec2> points;
    for (const double part : {0.0, 0.08, 0.2, 0.35, 0.55, 0.78, 1.0}) {
        points.emplace_back(nose * part,
                            tip_radius + (radius - tip_radius) * std::sin(part * std::numbers::pi / 2.0));
    }
    points.emplace_back(length - tail, radius);
    if (tail > 0.0) {
        points.emplace_back(length - tail / 2.0, radius + (tail_radius - radius) * 0.3);
        points.emplace_back(length, tail_radius);
    }
    return points;
}

/// Lengths and diameters: docs/reference/F16C_STORES.md and those of the other aircraft. Fins are drawn from
/// photographs.
const std::vector<Shape>& shapes() {
    static const std::vector<Shape> all{
        {"AIM-9M",
         2.87,
         0.0635,
         body(2.87, 0.0635, 0.10, 0.045, 0.0, 0.0),
         kMissileGray,
         {{0.30, 0.52, 0.45, 0.52, 0.19, 4, 45.0, kSteel},
          {2.23, 2.83, 2.50, 2.83, 0.315, 4, 45.0, kMissileGray}},
         {{0.0, 0.06, kGlass}, {0.72, 0.75, kYellow}, {1.35, 1.38, kBrown}}},
        {"AIM-9X",
         3.02,
         0.0635,
         body(3.02, 0.0635, 0.10, 0.045, 0.0, 0.0),
         kMissileGray,
         {{0.62, 0.80, 0.74, 0.80, 0.14, 4, 45.0, kSteel}, {2.62, 2.98, 2.76, 2.98, 0.2225, 4, 45.0, kSteel}},
         {{0.0, 0.06, kGlass}, {0.88, 0.91, kYellow}, {1.45, 1.48, kBrown}}},
        {"AIM-120C",
         3.66,
         0.089,
         body(3.66, 0.089, 0.50, 0.012, 0.0, 0.0),
         kMissileGray,
         {{1.62, 1.98, 1.90, 1.98, 0.24, 4, 45.0, kMissileGray},
          {3.28, 3.60, 3.40, 3.60, 0.24, 4, 45.0, kMissileGray}},
         {{0.0, 0.48, kWhite}, {1.12, 1.15, kYellow}, {2.20, 2.23, kBrown}}},
        {"GBU-12",
         3.28,
         0.1365,
         {{0.0, 0.03},
          {0.02, 0.05},
          {0.16, 0.055},
          {0.17, 0.09},
          {0.21, 0.09},
          {0.22, 0.05},
          {0.62, 0.06},
          {0.80, 0.075},
          {0.95, 0.10},
          {1.20, 0.13},
          {1.40, 0.1365},
          {2.10, 0.1365},
          {2.45, 0.11},
          {3.28, 0.10}},
         kOlive,
         {{0.46, 0.64, 0.54, 0.64, 0.21, 4, 45.0, kSteel}, {2.72, 3.24, 3.02, 3.24, 0.24, 4, 45.0, kOlive}},
         {{0.0, 0.03, kGlass}, {0.15, 0.62, kSteel}, {1.05, 1.09, kYellow}}},
        {"GBU-24",
         4.39,
         0.2285,
         {{0.0, 0.05},
          {0.03, 0.09},
          {0.12, 0.115},
          {0.62, 0.115},
          {0.95, 0.15},
          {1.35, 0.2285},
          {3.05, 0.2285},
          {3.55, 0.17},
          {4.39, 0.16}},
         kOlive,
         {{0.55, 0.80, 0.66, 0.80, 0.40, 4, 45.0, kSteel}, {3.50, 4.30, 4.10, 4.30, 0.50, 4, 45.0, kOlive}},
         {{0.0, 0.05, kGlass}, {0.05, 0.90, kSteel}, {1.42, 1.47, kYellow}}},
        {"GBU-31",
         3.88,
         0.2285,
         body(3.88, 0.2285, 1.05, 0.03, 0.75, 0.15),
         kGhost,
         {{1.25, 2.45, 1.35, 2.35, 0.27, 4, 0.0, kSteel}, {3.42, 3.84, 3.52, 3.84, 0.32, 4, 45.0, kSteel}},
         {{0.62, 0.67, kYellow}, {3.10, 3.88, kSteel}}},
        {"GBU-38",
         2.35,
         0.1365,
         body(2.35, 0.1365, 0.75, 0.02, 0.50, 0.09),
         kGhost,
         {{0.75, 0.95, 0.82, 0.95, 0.19, 4, 45.0, kSteel}, {2.05, 2.33, 2.12, 2.33, 0.18, 4, 45.0, kSteel}},
         {{0.42, 0.45, kYellow}, {1.80, 2.35, kSteel}}},
        {"GBU-54",
         2.45,
         0.1365,
         body(2.45, 0.1365, 0.85, 0.045, 0.50, 0.09),
         kGhost,
         {{0.85, 1.05, 0.92, 1.05, 0.19, 4, 45.0, kSteel}, {2.15, 2.43, 2.22, 2.43, 0.18, 4, 45.0, kSteel}},
         {{0.0, 0.04, kGlass}, {0.04, 0.16, kDark}, {0.52, 0.55, kYellow}, {1.90, 2.45, kSteel}}},
        {"GBU-32",
         3.04,
         0.1785,
         body(3.04, 0.1785, 0.95, 0.025, 0.65, 0.12),
         kGhost,
         {{1.05, 1.75, 1.13, 1.68, 0.225, 4, 0.0, kSteel}, {2.62, 3.00, 2.72, 3.00, 0.25, 4, 45.0, kSteel}},
         {{0.52, 0.56, kYellow}, {2.38, 3.04, kSteel}}},
        {"GBU-39",
         1.80,
         0.095,
         body(1.80, 0.095, 0.45, 0.012, 0.20, 0.06),
         kGhost,
         {{1.55, 1.76, 1.62, 1.76, 0.16, 4, 45.0, kSteel}},
         {{0.30, 0.33, kYellow}}},
        {"MK-82",
         2.21,
         0.1365,
         body(2.21, 0.1365, 0.80, 0.02, 0.75, 0.05),
         kOlive,
         {{1.72, 2.20, 1.90, 2.20, 0.19, 4, 45.0, kOlive}},
         {{0.36, 0.40, kYellow}}},
        {"AGM-65D",
         2.49,
         0.1525,
         body(2.49, 0.1525, 0.24, 0.07, 0.0, 0.0),
         kOlive,
         {{1.05, 2.10, 2.05, 2.10, 0.36, 4, 45.0, kOlive}, {2.20, 2.44, 2.28, 2.44, 0.36, 4, 45.0, kOlive}},
         {{0.0, 0.05, kGlass}, {0.70, 0.74, kYellow}, {1.80, 1.84, kBrown}}},
        {"AGM-88C",
         4.17,
         0.127,
         body(4.17, 0.127, 0.75, 0.015, 0.0, 0.0),
         kWhite,
         {{1.68, 2.28, 2.12, 2.22, 0.56, 4, 45.0, kWhite}, {3.78, 4.12, 3.95, 4.12, 0.30, 4, 45.0, kWhite}},
         {{0.0, 0.70, kGhost}, {1.30, 1.34, kYellow}, {2.60, 2.64, kBrown}}},
        {"TANK 370",
         5.40,
         0.335,
         body(5.40, 0.335, 1.75, 0.02, 1.95, 0.05),
         kGhost,
         {{4.62, 5.20, 4.92, 5.28, 0.46, 2, 0.0, kGhost}},
         {{1.95, 1.96, kDark}, {3.30, 3.31, kDark}}},
        {"TANK 600",
         6.60,
         0.40,
         body(6.60, 0.40, 2.10, 0.02, 2.30, 0.05),
         kGhost,
         {{5.75, 6.35, 6.05, 6.42, 0.55, 2, 0.0, kGhost}},
         {{2.30, 2.31, kDark}, {4.05, 4.06, kDark}}},
        {"TANK 330",
         4.60,
         0.36,
         body(4.60, 0.36, 1.35, 0.02, 1.55, 0.05),
         kGhost,
         {},
         {{1.55, 1.56, kDark}, {3.00, 3.01, kDark}}},
        {"AIM-7M",
         3.66,
         0.1015,
         body(3.66, 0.1015, 0.62, 0.012, 0.20, 0.08),
         kMissileGray,
         {{1.32, 1.72, 1.58, 1.72, 0.51, 4, 45.0, kMissileGray},
          {3.12, 3.56, 3.32, 3.50, 0.41, 4, 45.0, kMissileGray}},
         {{0.0, 0.50, kWhite}, {1.05, 1.08, kYellow}, {2.10, 2.13, kBrown}}},
        {"AGM-84D",
         3.84,
         0.1715,
         body(3.84, 0.1715, 0.42, 0.02, 0.45, 0.11),
         kWhite,
         {{1.55, 2.20, 1.90, 2.20, 0.457, 4, 45.0, kWhite}, {3.42, 3.78, 3.58, 3.78, 0.415, 4, 45.0, kWhite}},
         {{0.0, 0.36, kMissileGray}, {0.92, 0.95, kYellow}, {3.00, 3.03, kBrown}}},
        {"AGM-154A",
         4.06,
         0.20,
         body(4.06, 0.20, 0.95, 0.05, 0.70, 0.12),
         kGhost,
         {{1.70, 2.35, 1.95, 2.35, 0.36, 2, 0.0, kGhost}, {3.62, 4.02, 3.75, 4.02, 0.36, 6, 0.0, kGhost}},
         {{0.55, 0.58, kYellow}, {3.30, 3.31, kDark}}},
        {"AN/ASQ-228",
         1.83,
         0.165,
         {{0.0, 0.06}, {0.03, 0.11}, {0.10, 0.145}, {0.20, 0.165}, {1.65, 0.165}, {1.78, 0.13}, {1.83, 0.06}},
         kGhost,
         {},
         {{0.0, 0.12, kGlass}, {0.42, 0.44, kDark}}},
        {"TANK 300",
         5.00,
         0.30,
         body(5.00, 0.30, 1.50, 0.02, 1.80, 0.05),
         kGhost,
         {{4.30, 4.80, 4.55, 4.88, 0.40, 2, 0.0, kGhost}},
         {{1.70, 1.71, kDark}, {3.05, 3.06, kDark}}},
        {"ALQ-184",
         3.96,
         0.165,
         body(3.96, 0.165, 0.42, 0.03, 0.35, 0.07),
         kGhost,
         {},
         {{0.0, 0.40, kSteel}, {1.40, 1.42, kDark}, {2.55, 2.57, kDark}, {3.62, 3.96, kSteel}}},
        {"AN/AAQ-14",
         2.51,
         0.19,
         {{0.0, 0.06},
          {0.05, 0.13},
          {0.16, 0.17},
          {0.55, 0.17},
          {0.62, 0.19},
          {2.25, 0.19},
          {2.43, 0.15},
          {2.51, 0.08}},
         kGhost,
         {},
         {{0.0, 0.12, kGlass}, {0.58, 0.61, kDark}}},
        {"AN/AAQ-13",
         1.99,
         0.155,
         {{0.0, 0.08}, {0.04, 0.13}, {0.12, 0.155}, {1.80, 0.155}, {1.94, 0.12}, {1.99, 0.06}},
         kGhost,
         {},
         {{0.0, 0.06, kGlass}, {0.50, 0.52, kDark}}},
        {"AN/AAQ-33",
         2.52,
         0.15,
         {{0.0, 0.02}, {0.10, 0.075}, {0.28, 0.125}, {0.42, 0.15}, {2.30, 0.15}, {2.46, 0.12}, {2.52, 0.06}},
         kGhost,
         {},
         {{0.0, 0.30, kGlass}, {0.62, 0.64, kDark}, {2.44, 2.52, kDark}}},
        {"AN/AAQ-28",
         2.20,
         0.19,
         {{0.0, 0.05}, {0.03, 0.12}, {0.10, 0.165}, {0.20, 0.19}, {2.05, 0.19}, {2.16, 0.16}, {2.20, 0.08}},
         kGhost,
         {},
         {{0.0, 0.10, kGlass}, {0.45, 0.47, kDark}, {0.66, 0.68, kDark}}},
        {"AN/ASQ-213",
         1.42,
         0.10,
         body(1.42, 0.10, 0.22, 0.03, 0.20, 0.05),
         kGhost,
         {},
         {{0.0, 0.20, kSteel}}},
    };
    return all;
}

const Shape& shape_of(std::string_view name) {
    return *std::ranges::find(shapes(), name, &Shape::name);
}

/// `mesh_from_store` places the nose at the origin, pointing to -z, with +y up.
void add_store(SolidBuilder& builder, const Shape& shape, const glm::dmat4& mesh_from_store) {
    builder.set_frame(mesh_from_store);
    // One piece for each colour, cut at the ends of the bands.
    std::vector<double> cuts{0.0, shape.length};
    for (const Band& band : shape.bands) {
        cuts.push_back(band.from);
        cuts.push_back(band.to);
    }
    std::ranges::sort(cuts);
    const auto radius_at = [&](double z) {
        for (std::size_t i = 1; i < shape.profile.size(); ++i) {
            const glm::dvec2 a = shape.profile[i - 1];
            const glm::dvec2 b = shape.profile[i];
            if (z <= b.x) {
                return b.x > a.x ? a.y + (b.y - a.y) * std::clamp((z - a.x) / (b.x - a.x), 0.0, 1.0) : b.y;
            }
        }
        return shape.profile.back().y;
    };
    const int segments = shape.radius > 0.2 ? 24 : 14;
    for (std::size_t i = 1; i < cuts.size(); ++i) {
        const double from = cuts[i - 1];
        const double to = cuts[i];
        if (to - from < 1e-6) {
            continue;
        }
        const auto band = std::ranges::find_if(
            shape.bands, [&](const Band& each) { return from >= each.from - 1e-6 && to <= each.to + 1e-6; });
        std::vector<std::vector<glm::dvec3>> rings;
        const auto add_ring = [&](double z) {
            const double r = radius_at(z);
            rings.push_back(ring({0.0, 0.0, z}, {r, 0.0, 0.0}, {0.0, r, 0.0}, 2.0, segments));
        };
        add_ring(from);
        for (const glm::dvec2& point : shape.profile) {
            if (point.x > from + 1e-6 && point.x < to - 1e-6) {
                add_ring(point.x);
            }
        }
        add_ring(to);
        builder.skin(rings, band == shape.bands.end() ? shape.paint : band->paint);
    }
    builder.cylinder({0.0, 0.0}, shape.length, shape.length + 0.004, 0.8 * shape.profile.back().y,
                     0.8 * shape.profile.back().y, kDark, segments);
    for (const Fins& fins : shape.fins) {
        for (int i = 0; i < fins.count; ++i) {
            const double angle = glm::radians(fins.first_deg + i * 360.0 / fins.count);
            const glm::dvec3 out(std::cos(angle), std::sin(angle), 0.0);
            const glm::dvec3 along(0.0, 0.0, 1.0);
            glm::dmat4 fin(1.0);
            fin[0] = glm::dvec4(along, 0.0);
            fin[1] = glm::dvec4(out, 0.0);
            fin[2] = glm::dvec4(glm::cross(along, out), 0.0);
            builder.set_frame(mesh_from_store * fin);
            const double inside = 0.7 * std::min(radius_at(fins.root_from), radius_at(fins.root_to));
            const double thick = 0.004 + 0.01 * shape.radius;
            builder.plate({{fins.root_from, inside},
                           {fins.root_to, inside},
                           {fins.tip_to, fins.half_span},
                           {fins.tip_from, fins.half_span}},
                          -thick, thick, fins.paint);
        }
    }
}

glm::dmat4 at(const glm::dvec3& middle, const Shape& shape) {
    return glm::translate(glm::dmat4(1.0), middle - glm::dvec3(0.0, 0.0, shape.length / 2.0));
}

/// Below the wing, `height_m` high, down to where the frame is. Swept in front, thin like a wing.
void add_pylon(SolidBuilder& builder, double height_m, double front_m) {
    const auto slice = [&](double y, double from, double to) {
        std::vector<glm::dvec3> points;
        for (const glm::dvec2 p : {glm::dvec2(0.0, 0.0), {0.12, 0.7}, {0.35, 1.0}, {0.7, 0.8}, {1.0, 0.05}}) {
            points.emplace_back(0.055 * p.y, y, std::lerp(from, to, p.x));
        }
        for (const glm::dvec2 p : {glm::dvec2(0.7, 0.8), {0.35, 1.0}, {0.12, 0.7}}) {
            points.emplace_back(-0.055 * p.y, y, std::lerp(from, to, p.x));
        }
        return points;
    };
    builder.skin({slice(height_m, front_m, 1.25), slice(0.0, -0.75, 0.95)}, kGhost);
}

/// Low blisters on the shoulders behind the canopy. The surface under them is that of the 3D model.
void add_conformal_tanks(SolidBuilder& builder) {
    builder.set_frame(glm::dmat4(1.0));
    for (const double side : {-1.0, 1.0}) {
        std::vector<std::vector<glm::dvec3>> rings;
        constexpr double kFrom = -0.95;
        constexpr double kTo = 4.55;
        constexpr int kRings = 28;
        for (int i = 0; i <= kRings; ++i) {
            const double part = static_cast<double>(i) / kRings;
            const double z = std::lerp(kFrom, kTo, part);
            const double full =
                std::pow(std::min(1.0, part / 0.28), 0.6) * std::pow(std::min(1.0, (1.0 - part) / 0.45), 0.7);
            const double size = std::max(full, 0.02);
            const double shoulder = 0.655 - 0.025 * z; // Height of the skin 0.62 m from the middle.
            const glm::dvec3 across = glm::normalize(glm::dvec3(side * 0.86, -0.51, 0.0));
            const glm::dvec3 away(side * 0.51, 0.86, 0.0);
            rings.push_back(ring({side * 0.60, shoulder - 0.03, z}, across * (0.40 * std::sqrt(size)),
                                 away * (0.21 * size), 2.4, 24));
        }
        builder.skin(rings, kGhost);
    }
}

/// A BRU-61: two pairs of small bombs, one behind the other.
void add_small_bombs(SolidBuilder& builder, const Shape& shape, const glm::dvec3& end, int remaining) {
    builder.set_frame(glm::translate(glm::dmat4(1.0), end));
    builder.box({-0.09, -0.12, -1.75}, {0.09, 0.02, 1.75}, kSteel);
    const double behind = shape.length / 2.0 + 0.02;
    for (const double z : {-behind, behind}) {
        for (const double x : {-0.125, 0.125}) {
            if (remaining-- > 0)
                add_store(builder, shape, at(end + glm::dvec3(x, -0.12 - shape.radius, z), shape));
        }
    }
}

/// Along a conformal tank: `end` is the middle of its lower edge, and the second row hangs on its side.
void add_row(SolidBuilder& builder, const Shape& shape, const glm::dvec3& end, const aircraft::StoreFit& fit,
             int remaining) {
    if (fit.rack == "BRU-61") {
        for (const double z : {-1.80, 1.80}) {
            add_small_bombs(builder, shape, end + glm::dvec3(0.0, 0.0, z), remaining);
            remaining -= 4;
        }
        return;
    }
    const double side = end.x < 0.0 ? -1.0 : 1.0;
    const int rows = fit.count > 3 ? 2 : 1;
    const int in_row = fit.count / rows;
    const double spacing = shape.length + 0.04;
    for (int i = 0; i < in_row; ++i) {
        const glm::dvec3 hook = end + glm::dvec3(0.0, 0.0, spacing * (i - (in_row - 1) / 2.0));
        builder.set_frame(glm::translate(glm::dmat4(1.0), hook));
        builder.box({-0.05, -0.10, -0.45}, {0.05, 0.14, 0.45}, kGhost);
        if (i >= fit.count - remaining)
            add_store(builder, shape, at(hook - glm::dvec3(0.0, 0.10 + shape.radius, 0.0), shape));
        if (rows == 2) {
            const glm::dvec3 upper = hook + glm::dvec3(side * 0.05, 0.50, 0.0);
            builder.set_frame(glm::translate(glm::dmat4(1.0), upper));
            builder.box({-0.10, -0.05, -0.45}, {0.10, 0.05, 0.45}, kGhost);
            if (i + in_row >= fit.count - remaining)
                add_store(builder, shape,
                          at(upper + glm::dvec3(side * (0.10 + shape.radius), 0.0, 0.0), shape));
        }
    }
}

} // namespace

core::MeshData range_marker_mesh() {
    SolidBuilder builder;
    constexpr Paint kOrange{1, .14, .015, .45};
    for (int i = 0; i < 5; ++i) {
        const double r = 14. - i * 3.;
        const double y = .08 * i;
        builder.box({-r, y - .08, -r}, {r, y, r}, i % 2 == 0 ? kOrange : kWhite);
    }
    return builder.take();
}

core::MeshData missile_mesh(const aircraft::StoreType& type) {
    SolidBuilder builder;
    const auto& shape = shape_of(type.name);
    add_store(builder, shape, at(glm::dvec3(0), shape));
    return builder.take();
}

core::MeshData store_mesh(const aircraft::Loadout& loadout) {
    SolidBuilder builder;
    for (std::size_t i = 0; i < loadout.station_count(); ++i) {
        const aircraft::StationPlace& station = loadout.carriage().stations[i];
        const aircraft::StoreFit& fit = loadout.at(static_cast<aircraft::Station>(i));
        if (fit.type == nullptr) {
            continue;
        }
        if (station.mounting == Mounting::kSkin) {
            add_conformal_tanks(builder);
            continue;
        }
        const int remaining = loadout.remaining(static_cast<aircraft::Station>(i));
        const Shape& shape = shape_of(fit.type->name);
        const glm::dvec3 end = station.hook_m;
        const double side = end.x < 0.0 ? -1.0 : 1.0;
        if (station.mounting == Mounting::kWingTip) {
            if (remaining > 0)
                add_store(builder, shape,
                          at(end + glm::dvec3(side * (shape.radius + 0.02), 0.0, 0.0), shape));
            builder.set_frame(glm::translate(glm::dmat4(1.0), end));
            builder.box({-0.03, -0.02, -0.45}, {0.03, 0.02, 0.45}, kSteel); // Its hangers.
            continue;
        }
        if (station.mounting == Mounting::kRow) {
            add_row(builder, shape, end, fit, remaining);
            continue;
        }
        builder.set_frame(glm::translate(glm::dmat4(1.0), end));
        if (station.pylon_m > 0.0) {
            add_pylon(builder, station.pylon_m, station.pylon_front_m);
        }
        if (fit.type->role == aircraft::StoreRole::kAirToAir) {
            constexpr double kRail = 0.075;
            if (fit.count == 1) {
                builder.box({-0.035, -kRail, -1.25}, {0.035, 0.02, 1.25}, kGhost);
                if (remaining > 0)
                    add_store(builder, shape,
                              at(end - glm::dvec3(0.0, kRail + shape.radius + 0.008, 0.0), shape));
            } else {
                builder.box({-0.05, -0.10, -0.55}, {0.05, 0.02, 0.55}, kSteel);
                builder.box({-0.20, -0.10, -0.30}, {0.20, -0.05, 0.30}, kSteel);
                for (const double x : {-0.20, 0.20}) {
                    builder.set_frame(glm::translate(glm::dmat4(1.0), end));
                    builder.box({x - 0.035, -0.16, -1.25}, {x + 0.035, -0.04, 1.25}, kGhost);
                    if (remaining == 2 || (remaining == 1 && x > 0))
                        add_store(builder, shape, at(end + glm::dvec3(x, -0.168 - shape.radius, 0.0), shape));
                }
            }
        } else if (fit.rack == "BRU-61") {
            add_small_bombs(builder, shape, end, remaining);
        } else if (fit.count == 1) {
            const bool launcher = !fit.rack.empty();
            const double gap = launcher ? 0.10 : 0.03;
            builder.box({-0.05, -gap - 0.02, launcher ? -0.9 : -0.35}, {0.05, 0.02, launcher ? 0.9 : 0.35},
                        kSteel);
            // The tanks of the wing reach farther back, and the ones between the wheels hang behind the nose
            // gear.
            const glm::dvec3 middle = end - glm::dvec3(0.0, gap + shape.radius, 0.0);
            if (remaining > 0)
                add_store(builder, shape, at(middle, shape));
        } else {
            // A triple rack: one below, one on each shoulder. With two bombs the inner shoulder stays empty,
            // away from the wheels and the tank. BRU-57 carries two side by side.
            const bool triple = fit.rack == "TER-9/A";
            builder.skin({ring({0.0, -0.10, -0.95}, {0.02, 0.0, 0.0}, {0.0, 0.02, 0.0}, 2.6),
                          ring({0.0, -0.10, -0.70}, {0.075, 0.0, 0.0}, {0.0, 0.075, 0.0}, 2.6),
                          ring({0.0, -0.10, 0.70}, {0.075, 0.0, 0.0}, {0.0, 0.075, 0.0}, 2.6),
                          ring({0.0, -0.10, 0.95}, {0.03, 0.0, 0.0}, {0.0, 0.03, 0.0}, 2.6)},
                         kSteel);
            builder.box({-0.04, -0.06, -0.40}, {0.04, 0.02, 0.40}, kSteel);
            const double reach = shape.radius + 0.105;
            std::vector<glm::dvec2> places;
            if (triple) {
                places = {{0.0, -0.10 - reach}, {side * reach * 0.94, -0.10 - 0.1 * reach}};
                if (fit.count == 3) {
                    places.emplace_back(-side * reach * 0.94, -0.10 - 0.1 * reach);
                }
            } else {
                places = {{-reach * 0.95, -0.17}, {reach * 0.95, -0.17}};
            }
            places.resize(static_cast<std::size_t>(remaining));
            for (const glm::dvec2& offset : places) {
                add_store(builder, shape, at(end + glm::dvec3(offset, 0.0), shape));
            }
        }
    }
    return builder.take();
}

} // namespace circuit::game

#include "game/cockpit_f35a_shapes.h"

#include "game/cockpit_grips.h"
#include "game/cockpit_paint.h"
#include "game/cockpit_panels.h"
#include "game/cockpit_pieces.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <utility>
#include <vector>

namespace circuit::game {
namespace {

constexpr double kFloorM = kCockpitFloorM;
constexpr double kConsoleTopM = 0.48;
constexpr double kConsoleFrontM = -3.21;
constexpr double kConsoleRearM = -2.36;
constexpr double kConsoleInnerM = 0.262;
constexpr double kBulkheadM = -2.15;
constexpr double kAuxInnerM = 0.267;
constexpr double kBowM = -3.28; ///< Of the canopy, as in tools/make_f35a.py.

constexpr Paint kRail{0.030, 0.031, 0.029, 0.0}; ///< Brown-black beams and hood.
constexpr Paint kHood{0.024, 0.024, 0.022, 0.0, Finish::kPolymer};
constexpr Paint kFastener{0.060, 0.058, 0.056, 0.0, Finish::kMetal};
constexpr Paint kPale{0.40, 0.40, 0.385, 0.0};
constexpr Paint kWeave{0.024, 0.026, 0.032, 0.0, Finish::kCloth};
constexpr Paint kWebbing{0.060, 0.072, 0.095, 0.0, Finish::kCloth}; ///< Blue-grey.
constexpr Paint kCable{0.030, 0.045, 0.075, 0.0, Finish::kCloth};
constexpr Paint kLoopYellow{0.62, 0.38, 0.02, 0.0, Finish::kPolymer};

/// The edge of the opening in f35a_lod0.glb; the walls are inside its skin.
constexpr std::array<TubStation, 13> kStations = {{
    {-4.25, 0.048, 0.697, 0.300},
    {-4.10, 0.192, 0.723, 0.350},
    {-4.00, 0.260, 0.728, 0.400},
    {-3.75, 0.360, 0.749, 0.480},
    {-3.50, 0.438, 0.756, 0.530},
    {-3.25, 0.484, 0.797, 0.560},
    {-2.85, 0.524, 0.858, 0.560},
    {-2.55, 0.529, 0.924, 0.560},
    {-2.20, 0.497, 1.020, 0.560},
    {-2.00, 0.475, 1.062, 0.540},
    {-1.75, 0.390, 1.157, 0.450},
    {-1.52, 0.266, 1.293, 0.300},
    {-1.36, 0.030, 1.385, 0.100},
}};

/// Between two of them.
TubStation station_at(double z_m) {
    std::size_t i = 0;
    while (i + 2 < kStations.size() && kStations.at(i + 1).z_m < z_m) {
        ++i;
    }
    const TubStation& a = kStations.at(i);
    const TubStation& b = kStations.at(i + 1);
    const double t = std::clamp((z_m - a.z_m) / (b.z_m - a.z_m), 0.0, 1.0);
    return {z_m, glm::mix(a.sill_half_m, b.sill_half_m, t), glm::mix(a.sill_height_m, b.sill_height_m, t),
            glm::mix(a.wall_half_m, b.wall_half_m, t)};
}

glm::dmat4 turned_to(const glm::dvec3& origin, double lean_deg, double turn_deg = 0.0) {
    const glm::dmat4 turned = glm::rotate(glm::translate(glm::dmat4(1.0), origin), glm::radians(turn_deg),
                                          glm::dvec3(0.0, 1.0, 0.0));
    return glm::rotate(turned, glm::radians(-lean_deg), glm::dvec3(1.0, 0.0, 0.0));
}

glm::dvec2 mm(double x, double y) {
    return glm::dvec2(x, y) * 0.001;
}

/// z along `out`, x along `right` as far as that allows.
glm::dmat4 lying(const glm::dvec3& place, const glm::dvec3& out, const glm::dvec3& right) {
    const glm::dvec3 z = glm::normalize(out);
    const glm::dvec3 y = glm::normalize(glm::cross(z, right));
    return {glm::dvec4(glm::cross(y, z), 0.0), glm::dvec4(y, 0.0), glm::dvec4(z, 0.0),
            glm::dvec4(place, 1.0)};
}

/// A flat screw with a cross.
void add_screw_head(SolidBuilder& solid, const glm::dvec2& at, double z, double radius, const Paint& paint) {
    solid.cylinder(at, z, z + radius * 0.35, radius, radius * 0.86, paint, 12);
    solid.line(at - glm::dvec2(radius * 0.5, 0.0), at + glm::dvec2(radius * 0.5, 0.0),
               z + radius * 0.35 + 0.0001, radius * 0.22, kBlack);
    solid.line(at - glm::dvec2(0.0, radius * 0.5), at + glm::dvec2(0.0, radius * 0.5),
               z + radius * 0.35 + 0.0001, radius * 0.22, kBlack);
}

/// A cover plate with screws along its edge.
void add_cover(SolidBuilder& solid, const glm::dvec2& middle, const glm::dvec2& half, double z,
               const Paint& paint, int across, int along) {
    solid.box({middle - half, z}, {middle + half, z + 0.0016}, paint);
    for (int i = 0; i < across; ++i) {
        for (int j = 0; j < along; ++j) {
            if (i > 0 && i + 1 < across && j > 0 && j + 1 < along) {
                continue;
            }
            const glm::dvec2 share(across > 1 ? 2.0 * i / (across - 1) - 1.0 : 0.0,
                                   along > 1 ? 2.0 * j / (along - 1) - 1.0 : 0.0);
            add_screw_head(solid, middle + share * (half - 0.0075), z + 0.0016, 0.0034, kMetal);
        }
    }
}

/// Side walls, the dark beam along the edge of the canopy with its bolts, and the floor.
void add_walls(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    solid.set_casts_shadow(false);
    const auto profile = [](double side, const TubStation& at) {
        const double in = std::min(1.0, at.sill_half_m / 0.30);
        const double low = at.z_m > kBulkheadM - 0.01 ? at.sill_height_m - 0.10 : kFloorM;
        const double knee = std::max(low, 0.46);
        const double s = at.sill_half_m;
        const double h = at.sill_height_m;
        const auto point = [&](double x, double y) { return glm::dvec3(side * x, y, at.z_m); };
        // From outside over the beam and down the wall.
        return std::array<glm::dvec3, 9>{point(s - 0.003, h + 0.004),
                                         point(s - 0.030 * in, h + 0.002),
                                         point(s - 0.048 * in, h - 0.012),
                                         point(s - 0.052 * in, h - 0.030),
                                         point(s - 0.050 * in, h - 0.078),
                                         point(s - 0.016 * in, h - 0.088),
                                         point(at.wall_half_m, knee + 0.06),
                                         point(at.wall_half_m, low),
                                         point(0.0, low)};
    };
    for (const double side : {-1.0, 1.0}) {
        for (std::size_t i = 0; i + 1 < kStations.size(); ++i) {
            const auto near = profile(side, kStations.at(i));
            const auto far = profile(side, kStations.at(i + 1));
            solid.skin({{near.begin(), near.begin() + 5}, {far.begin(), far.begin() + 5}}, kRail, false);
            for (std::size_t j = 4; j + 1 < near.size(); ++j) {
                solid.skin({{near.at(j), near.at(j + 1)}, {far.at(j), far.at(j + 1)}},
                           j == 4 ? kRail : (j == 7 ? kPanelGray : kF35Gray), false);
            }
        }
        // Large flat bolts along the beam, in two rows out of step.
        for (int i = 0; i < 21; ++i) {
            const double z = -3.36 + 0.062 * i;
            const TubStation at = station_at(z);
            const double down = i % 2 == 0 ? 0.042 : 0.066;
            solid.set_frame(lying({side * (at.sill_half_m - 0.0514), at.sill_height_m - down, z},
                                  {-side, 0.0, 0.0}, {0.0, 0.0, side}));
            solid.cylinder({0.0, 0.0}, 0.0, 0.0012, 0.0068, 0.0062, kFastener, 16);
        }
        solid.set_frame(glm::dmat4(1.0));
        // The seal that the canopy closes on.
        std::vector<glm::dvec3> seal;
        for (int i = 0; i <= 24; ++i) {
            const TubStation at = station_at(-4.0 + 1.85 * i / 24.0);
            seal.emplace_back(side * (at.sill_half_m - 0.008), at.sill_height_m + 0.006, at.z_m);
        }
        solid.rod(seal, 0.0060, kRubber, 10);
    }
    solid.set_casts_shadow(true);
    solid.box({-0.545, kFloorM, kBulkheadM}, {0.545, 0.70, kBulkheadM + 0.02}, kF35Gray);
    const TubStation& front = kStations.front();
    solid.face({glm::dvec3(-front.wall_half_m, kFloorM, front.z_m),
                {front.wall_half_m, kFloorM, front.z_m},
                {front.sill_half_m, front.sill_height_m, front.z_m},
                {-front.sill_half_m, front.sill_height_m, front.z_m}},
               kPanelGray);
    // Where the heels slide.
    for (const double x : {-kPedalApartM, kPedalApartM}) {
        solid.box({x - 0.055, kFloorM, -3.80}, {x + 0.055, kFloorM + 0.003, -3.25}, kPanelGray);
        for (int i = 0; i < 6; ++i) {
            solid.rod({{x - 0.045 + 0.018 * i, kFloorM + 0.002, -3.78},
                       {x - 0.045 + 0.018 * i, kFloorM + 0.002, -3.28}},
                      0.0026, kPanelGray, 6);
        }
    }
}

/// White fittings that straps are tied to, slots for the hands, and what hangs under the beam.
void add_beam_fittings(SolidBuilder& solid) {
    // A square whose sides curve in.
    std::vector<glm::dvec2> star;
    for (int i = 0; i < 24; ++i) {
        const double angle = 2.0 * std::numbers::pi * i / 24.0;
        const double reach = 0.0170 + 0.0100 * std::pow(std::abs(std::sin(2.0 * angle)), 1.5);
        star.emplace_back(reach * std::cos(angle), reach * 0.82 * std::sin(angle));
    }
    for (const double side : {-1.0, 1.0}) {
        for (const double z : {-3.06, -2.56}) {
            const TubStation at = station_at(z);
            solid.set_frame(lying({side * (at.sill_half_m - 0.0400), at.sill_height_m - 0.0040, z},
                                  {-side * 0.55, 0.83, 0.0}, {0.0, 0.0, side}));
            solid.plate(star, 0.0005, 0.0040, kPale);
            solid.box({-0.0085, -0.0040, 0.0036}, {0.0085, 0.0040, 0.0042}, kBlack);
            for (const double x : {-0.0162, 0.0162}) {
                for (const double y : {-0.0132, 0.0132}) {
                    solid.cylinder({x, y}, 0.0036, 0.0044, 0.0028, 0.0025, kFastener, 12);
                }
            }
        }
        const TubStation at = station_at(-2.84);
        solid.set_frame(lying({side * (at.sill_half_m - 0.0400), at.sill_height_m - 0.0040, -2.84},
                              {-side * 0.55, 0.83, 0.0}, {0.0, 0.0, side}));
        solid.loft({{{0.0, 0.0, 0.0002}, {0.040, 0.0, 0.0}, {0.0, 0.0110, 0.0}, 4.0},
                    {{0.0, 0.0, 0.0014}, {0.040, 0.0, 0.0}, {0.0, 0.0110, 0.0}, 4.0}},
                   kBlack, 1, 24);
        solid.box({-0.016, -0.014, 0.0010}, {0.016, -0.003, 0.0080}, kPale);
        // Brackets from the beam down to the consoles.
        solid.set_frame(glm::dmat4(1.0));
        for (const double z : {-2.72, -2.42}) {
            const TubStation by = station_at(z);
            solid.skin({ring({side * (by.sill_half_m - 0.030), by.sill_height_m - 0.085, z},
                             {0.030, 0.0, 0.0}, {0.0, 0.0, 0.020}, 8.0, 20),
                        ring({side * (by.sill_half_m + 0.005), 0.62, z - 0.02}, {0.022, 0.0, 0.0},
                             {0.0, 0.0, 0.018}, 8.0, 20),
                        ring({side * 0.535, kConsoleTopM - 0.01, z - 0.03}, {0.020, 0.0, 0.0},
                             {0.0, 0.0, 0.018}, 8.0, 20)},
                       kF35Gray);
        }
    }
    solid.set_frame(glm::dmat4(1.0));
    // Yellow lever of the canopy, under the beam on the left.
    solid.loft({{{-0.508, 0.655, -3.000}, {0.0, 0.005, 0.0}, {0.008, 0.0, 0.0}, 4.0},
                {{-0.504, 0.655, -2.985}, {0.0, 0.010, 0.0}, {0.008, 0.0, 0.0}, 4.0},
                {{-0.504, 0.652, -2.905}, {0.0, 0.010, 0.0}, {0.008, 0.0, 0.0}, 4.0},
                {{-0.512, 0.650, -2.890}, {0.0, 0.006, 0.0}, {0.006, 0.0, 0.0}, 4.0}},
               kYellow, 2, 20);
    // Handle that breaks the canopy, on the right beam.
    const TubStation at = station_at(-3.00);
    const glm::dvec3 foot(at.sill_half_m - 0.062, at.sill_height_m - 0.024, -3.00);
    solid.rod({foot + glm::dvec3(0.008, -0.006, -0.085), foot + glm::dvec3(0.0, 0.0, -0.030), foot}, 0.0070,
              kDarkMetal, 14);
    for (int i = 0; i < 7; ++i) {
        const glm::dvec3 from = foot + glm::dvec3(0.0, -0.030 + 0.0086 * i, 0.0);
        solid.rod({from, from + glm::dvec3(0.0, 0.0086, 0.0)}, 0.0078, i % 2 == 0 ? kBlack : kLoopYellow, 14);
    }
}

/// Dark cladding of the canopy's bow, with a handle on each side to pull oneself up by.
void add_bow(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    const auto on_bow = [](double angle, double in_m) {
        const double c = std::cos(angle);
        return glm::dvec3(-(0.485 - in_m) * std::copysign(std::pow(std::abs(c), 0.92), c),
                          0.77 + (0.55 - in_m) * std::pow(std::max(std::sin(angle), 0.0), 0.85), kBowM);
    };
    std::vector<std::vector<glm::dvec3>> rings;
    constexpr int kPieces = 36;
    for (int i = 0; i <= kPieces; ++i) {
        const double angle = std::numbers::pi * i / kPieces;
        const glm::dvec3 middle = on_bow(angle, 0.004);
        const glm::dvec3 out = glm::normalize(middle - on_bow(angle, 0.05));
        rings.push_back(ring(middle, {0.0, 0.0, -0.034}, out * 0.0235, 7.0, 24));
    }
    solid.skin(rings, kRail);
    for (int i = 1; i < kPieces; ++i) {
        const double angle = std::numbers::pi * i / kPieces;
        const glm::dvec3 middle = on_bow(angle, 0.0278);
        const glm::dvec3 in = glm::normalize(on_bow(angle, 0.05) - middle);
        for (const double z : {-0.024, 0.024}) {
            const glm::dvec3 at = middle + glm::dvec3(0.0, 0.0, z);
            solid.rod({at - in * 0.001, at + in * 0.0008}, 0.0032, kFastener, 8);
        }
    }
    for (const double side : {-1.0, 1.0}) {
        const double from = side < 0.0 ? 0.42 : std::numbers::pi - 0.42;
        const double to = side < 0.0 ? 0.80 : std::numbers::pi - 0.80;
        const auto path = [&](double share, double in_m) {
            return on_bow(std::lerp(from, to, share), in_m) + glm::dvec3(0.0, 0.0, 0.030);
        };
        solid.rod({path(0.0, 0.020), path(0.0, 0.050), path(0.04, 0.056), path(0.35, 0.058),
                   path(0.65, 0.058), path(0.96, 0.056), path(1.0, 0.050), path(1.0, 0.020)},
                  0.0072, kBlack, 12);
    }
}

/// From the hood's lip over the display forward to the windshield, smooth across and along.
void add_hood(SolidBuilder& solid) {
    constexpr int kPoints = 41;
    // The lip follows the frame of the display with cut corners. x right, y up on Surface::kMain.
    const std::array<glm::dvec2, 9> outline{mm(-299, -262), mm(-301, -120), mm(-299, -50),
                                            mm(-256, 6),    mm(0, 12),      mm(256, 6),
                                            mm(299, -50),   mm(301, -120),  mm(299, -262)};
    std::array<double, outline.size()> along{};
    for (std::size_t i = 1; i < outline.size(); ++i) {
        along.at(i) = along.at(i - 1) + glm::distance(outline.at(i), outline.at(i - 1));
    }
    const glm::dmat4 main = f35_surface(Surface::kMain);
    std::vector<glm::dvec3> lip;
    std::vector<glm::dvec3> under;
    std::vector<glm::dvec3> back;
    for (int i = 0; i < kPoints; ++i) {
        const double at = along.back() * i / (kPoints - 1);
        std::size_t k = 0;
        while (k + 2 < along.size() && along.at(k + 1) < at) {
            ++k;
        }
        const glm::dvec2 point =
            glm::mix(outline.at(k), outline.at(k + 1), (at - along.at(k)) / (along.at(k + 1) - along.at(k)));
        // It stands out farthest over the top and runs out down the sides.
        const double share = std::clamp((point.y + 0.262) / 0.262, 0.0, 1.0);
        const double out = 0.010 + 0.045 * std::sqrt(share);
        const glm::dvec2 inside = point + glm::normalize(mm(0, -130) - point) * 0.0055;
        lip.emplace_back(main * glm::dvec4(point, out, 1.0));
        under.emplace_back(main * glm::dvec4(inside, out - 0.0015, 1.0));
        back.emplace_back(main * glm::dvec4(inside, -0.02, 1.0));
    }
    // Arches over the nose: half width, height of the edge and of the middle.
    struct Arch {
        double z_m;
        double half_m;
        double edge_m;
        double middle_m;
        double squareness;
    };
    std::vector<std::vector<glm::dvec3>> rings{lip};
    for (const Arch& arch : {Arch{-3.58, 0.402, 0.744, 1.030, 3.4}, Arch{-3.74, 0.352, 0.745, 0.955, 3.0},
                             Arch{-3.92, 0.285, 0.738, 0.876, 2.6}, Arch{-4.10, 0.180, 0.726, 0.796, 2.3},
                             Arch{-4.26, 0.036, 0.702, 0.715, 2.0}}) {
        std::vector<glm::dvec3> points;
        for (int i = 0; i < kPoints; ++i) {
            const double angle = std::numbers::pi * i / (kPoints - 1);
            const double c = std::cos(angle);
            const double power = 2.0 / arch.squareness;
            points.emplace_back(
                -arch.half_m * std::copysign(std::pow(std::abs(c), power), c),
                arch.edge_m + (arch.middle_m - arch.edge_m) * std::pow(std::sin(angle), power), arch.z_m);
        }
        rings.push_back(std::move(points));
    }
    solid.set_frame(glm::dmat4(1.0));
    std::ranges::reverse(rings);
    solid.skin(rings, kHood, false);
    solid.skin({lip, under}, kHood, false);
    solid.skin({under, back}, kBlack, false);
    // A lamp under each corner of the lip.
    for (const double side : {-1.0, 1.0}) {
        solid.set_frame(glm::rotate(glm::translate(main, glm::dvec3(side * 0.262, -0.030, 0.012)),
                                    glm::radians(side * 40.0), glm::dvec3(0.0, 0.0, 1.0)));
        solid.rod({{0.0, 0.004, 0.0}, {0.0, -0.022, 0.010}}, 0.0068, kBlack, 14);
        solid.rod({{0.0, -0.022, 0.010}, {0.0, -0.025, 0.0113}}, 0.0058, kPale, 14);
    }
}

/// The frame of the large display: a deep black bezel on a light panel.
void add_display_frame(SolidBuilder& solid) {
    solid.set_frame(f35_surface(Surface::kMain));
    solid.plate({mm(-283, -250), mm(283, -250), mm(290, -62), mm(246, -4), mm(-246, -4), mm(-290, -62)},
                -0.030, -0.001, kPlateBlack);
    // Bevels from the edge down to the glass.
    const glm::dvec2 low = mm(-256, -229);
    const glm::dvec2 high = mm(256, -22);
    const auto bevel = [&](const glm::dvec2& a, const glm::dvec2& b, const glm::dvec2& out) {
        constexpr double kTopM = 0.0095;
        solid.face({glm::dvec3(a, 0.0), {b, 0.0}, {b + out * 0.007, kTopM}, {a + out * 0.007, kTopM}},
                   kPlateBlack);
    };
    bevel({high.x, low.y}, {low.x, low.y}, {0.0, -1.0});
    bevel({low.x, high.y}, {high.x, high.y}, {0.0, 1.0});
    bevel({low.x, low.y}, {low.x, high.y}, {-1.0, 0.0});
    bevel({high.x, high.y}, {high.x, low.y}, {1.0, 0.0});
    solid.box({low.x - 0.026, low.y - 0.020, 0.0}, {high.x + 0.026, low.y - 0.007, 0.0095}, kPlateBlack);
    solid.box({low.x - 0.008, high.y + 0.007, 0.0}, {high.x + 0.008, high.y + 0.017, 0.0095}, kPlateBlack);
    for (const double side : {-1.0, 1.0}) {
        const double inner = side * (high.x + 0.007);
        const double outer = side * (high.x + 0.028);
        solid.box({std::min(inner, outer), low.y - 0.010, 0.0}, {std::max(inner, outer), -0.062, 0.0095},
                  kPlateBlack);
        solid.box({std::min(inner, side * 0.264), -0.063, 0.0},
                  {std::max(inner, side * 0.264), -0.024, 0.0095}, kPlateBlack);
        for (const double y : {-0.082, -0.135, -0.188, -0.226}) {
            add_screw_head(solid, {side * (high.x + 0.0175), y}, 0.0095, 0.0052, kBlack);
        }
    }
    for (const double x : {-0.225, -0.135, -0.045, 0.045, 0.135, 0.225}) {
        add_screw_head(solid, {x, high.y + 0.0118}, 0.0095, 0.0042, kBlack);
        if (std::abs(x) > 0.1) {
            add_screw_head(solid, {x, low.y - 0.0135}, 0.0095, 0.0048, kBlack);
        }
    }
}

/// Light frames beside the display that carry the two black strips on each side.
void add_side_frames(SolidBuilder& solid) {
    for (const Surface surface : {Surface::kLeftAux, Surface::kRightAux}) {
        const double side = surface == Surface::kLeftAux ? -1.0 : 1.0;
        const glm::dmat4 frame = f35_surface(surface);
        solid.set_frame(frame);
        const std::array<glm::dvec2, 8> half{mm(0, -6),    mm(238, -6), mm(206, 120), mm(166, 250),
                                             mm(122, 348), mm(80, 430), mm(64, 464),  mm(0, 464)};
        std::vector<glm::dvec2> outline;
        outline.reserve(half.size());
        for (const glm::dvec2& point : half) {
            outline.emplace_back(side * point.x, point.y);
        }
        if (side < 0.0) {
            std::ranges::reverse(outline);
        }
        solid.plate(outline, -0.024, -0.0005, kF35Gray);
        // A raised rim at its edges, and a ridge between the strips.
        const auto rim = [&](const std::vector<glm::dvec2>& path, double radius) {
            std::vector<glm::dvec3> points;
            points.reserve(path.size());
            for (const glm::dvec2& at : path) {
                points.emplace_back(side * at.x, at.y, -0.001);
            }
            solid.rod(points, radius, kF35Gray, 10);
        };
        rim({mm(3, 0), mm(3, 462)}, 0.0055);
        rim({mm(234, -2), mm(203, 120), mm(163, 250), mm(119, 347), mm(77, 429), mm(61, 460)}, 0.0050);
        rim({mm(65, 4), mm(65, 410)}, 0.0042);
        // From the outer edge to the wall, and from the inner one forward along the foot well.
        solid.set_frame(glm::dmat4(1.0));
        std::vector<glm::dvec3> edge;
        std::vector<glm::dvec3> wall;
        for (std::size_t i = 1; i + 1 < half.size(); ++i) {
            const glm::dvec3 at(frame * glm::dvec4(side * half.at(i).x, half.at(i).y, -0.004, 1.0));
            const TubStation by = station_at(at.z - 0.10);
            edge.push_back(at);
            const double share = std::clamp((at.y - 0.52) / (by.sill_height_m - 0.60), 0.0, 1.0);
            wall.emplace_back(side * glm::mix(by.wall_half_m, by.sill_half_m - 0.01, share),
                              std::min(at.y + 0.02, by.sill_height_m + 0.02), at.z - 0.10);
        }
        solid.skin({side < 0.0 ? edge : wall, side < 0.0 ? wall : edge}, kF35Gray, false);
        const glm::dvec3 top(frame * glm::dvec4(0.0, 0.464, 0.0, 1.0));
        const double inner = side * kAuxInnerM;
        solid.face({glm::dvec3(inner, kFloorM, kConsoleFrontM),
                    {inner, kConsoleTopM, kConsoleFrontM},
                    {inner, top.y, top.z},
                    {inner, kFloorM, top.z - 0.02}},
                   kF35Gray);
        // The shoulder between them and the display.
        const glm::dmat4 main = f35_surface(Surface::kMain);
        std::vector<glm::dvec3> strip;
        std::vector<glm::dvec3> panel;
        for (const auto& [low, high] : {std::pair{464.0, -96.0}, std::pair{410.0, -140.0},
                                        std::pair{350.0, -190.0}, std::pair{270.0, -250.0}}) {
            strip.emplace_back(frame * glm::dvec4(mm(0, low), -0.002, 1.0));
            panel.emplace_back(main * glm::dvec4(mm(side * 286, high), -0.006, 1.0));
        }
        solid.skin({side < 0.0 ? strip : panel, side < 0.0 ? panel : strip}, kF35Gray, false);
    }
}

/// Between the knees: a tapering light box with a foot.
void add_center_pedestal(SolidBuilder& solid) {
    const glm::dmat4 frame = f35_surface(Surface::kPedestal);
    solid.set_frame(frame);
    solid.plate({mm(-62, -296), mm(62, -296), mm(90, -208), mm(90, 2), mm(-90, 2), mm(-90, -208)}, -0.10,
                -0.0005, kF35Gray);
    // A cover plate on it, and the handle that moves the pedals.
    add_cover(solid, mm(20, -164), mm(62, 32), -0.0005, kLightGray, 2, 3);
    solid.skin({ring({-0.066, -0.164, 0.0}, {0.0090, 0.0, 0.0}, {0.0, 0.029, 0.0}, 2.4, 28),
                ring({-0.066, -0.164, 0.0130}, {0.0100, 0.0, 0.0}, {0.0, 0.031, 0.0}, 2.4, 28),
                ring({-0.066, -0.164, 0.0160}, {0.0080, 0.0, 0.0}, {0.0, 0.028, 0.0}, 2.4, 28)},
               kKnobGray);
    solid.text(mm(-66, -164), 0.0163, 0.0062, "PEDAL ADJ", kLettering, glm::radians(90.0));
    // Plug for the suit, and the air outlet.
    solid.cylinder(mm(-44, -226), 0.0, 0.010, 0.0115, 0.0110, kDarkMetal, 24);
    solid.cylinder(mm(-44, -226), 0.010, 0.0104, 0.0092, 0.0092, kBlack, 20);
    for (int i = 0; i < 6; ++i) {
        const double angle = glm::radians(60.0 * i);
        solid.cylinder(mm(-44, -226) + glm::dvec2(std::cos(angle), std::sin(angle)) * 0.0052, 0.0104, 0.0116,
                       0.0009, 0.0009, kMetal, 6);
    }
    solid.box({mm(5, -264), 0.0}, {mm(57, -212), 0.0030}, kLightGray);
    for (const double x : {11.0, 51.0}) {
        for (const double y : {-258.0, -218.0}) {
            add_screw_head(solid, mm(x, y), 0.0030, 0.0032, kMetal);
        }
    }
    solid.set_frame(frame * glm::translate(glm::dmat4(1.0), glm::dvec3(mm(31, -238), 0.003)));
    solid.turned(std::array<glm::dvec2, 6>{{{0.0190, 0.0},
                                            {0.0190, 0.0130},
                                            {0.0165, 0.0160},
                                            {0.0140, 0.0130},
                                            {0.0125, 0.0040},
                                            {0.0, 0.0040}}},
                 kPale, 32);
    solid.turned(
        std::array<glm::dvec2, 4>{{{0.0060, 0.0040}, {0.0070, 0.0090}, {0.0050, 0.0110}, {0.0, 0.0112}}},
        kPale, 24);
    // Down to the floor.
    solid.set_frame(glm::dmat4(1.0));
    const glm::dvec3 foot(frame * glm::dvec4(0.0, -0.290, -0.050, 1.0));
    solid.skin({ring(foot, {0.060, 0.0, 0.0}, {0.0, 0.0, 0.046}, 9.0, 28),
                ring({0.0, kFloorM, foot.z - 0.03}, {0.074, 0.0, 0.0}, {0.0, 0.0, 0.055}, 9.0, 28)},
               kF35Gray);
    solid.box({-0.060, 0.42, -3.56}, {0.060, 0.80, -3.44}, kPanelGray);
    // Wires that run down beside it.
    for (const double side : {-1.0, 1.0}) {
        solid.rod({{side * 0.100, 0.82, -3.44},
                   {side * 0.096, 0.72, -3.415},
                   {side * 0.099, 0.60, -3.365},
                   {side * 0.090, 0.45, -3.345},
                   {side * 0.110, 0.30, -3.355},
                   {side * 0.170, kFloorM + 0.006, -3.400}},
                  0.0038, kCable, 8);
    }
}

void add_consoles(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    for (const double side : {-1.0, 1.0}) {
        const double inner = side * kConsoleInnerM;
        const double outer = side * 0.556;
        solid.box({std::min(inner, outer), kFloorM, kConsoleFrontM},
                  {std::max(inner, outer), kConsoleTopM, kConsoleRearM}, kF35Gray);
        solid.box({std::min(inner, outer), kFloorM, kConsoleRearM},
                  {std::max(inner, outer), kConsoleTopM + 0.05, kBulkheadM}, kF35Gray);
        // The round edge that the legs touch.
        solid.rod(
            {{inner, kConsoleTopM - 0.005, kConsoleFrontM}, {inner, kConsoleTopM - 0.005, kConsoleRearM}},
            0.0075, kF35Gray, 12);
        for (int i = 0; i < 12; ++i) {
            const double z = kConsoleFrontM + 0.03 + 0.07 * i;
            solid.rod({{inner, 0.450, z}, {inner - side * 0.0016, 0.450, z}}, 0.0036, kMetal, 8);
        }
    }
    // Left: the housing of the throttle's rail, with a strip of cloth in the slot.
    solid.set_frame(f35_surface(Surface::kLeftConsole));
    solid.box({mm(-212, -342), 0.0}, {mm(-50, -22), 0.0100}, kPlateBlack);
    solid.box({mm(-160, -322), 0.0100}, {mm(-70, -40), 0.0130}, kPlateBlack);
    solid.box({mm(-125, -300), 0.0128}, {mm(-105, -62), 0.0136}, kBlack);
    for (const double x : {-120.0, -110.0}) {
        solid.box({mm(x - 4.6, -299), 0.0130}, {mm(x + 4.6, -63), 0.0144},
                  Paint{0.20, 0.20, 0.19, 0.0, Finish::kCloth});
    }
    for (const double y : {-310.0, -240.0, -170.0, -100.0, -50.0}) {
        for (const double x : {-154.0, -76.0}) {
            add_screw_head(solid, mm(x, y), 0.0130, 0.0024, kMetal);
        }
        add_screw_head(solid, mm(-204, y), 0.0100, 0.0034, kFastener);
    }
    for (const auto& [y, word] :
         {std::pair{-74.0, "MAX"}, std::pair{-150.0, "MIL"}, std::pair{-284.0, "IDLE"}}) {
        solid.text(mm(-94, y), 0.0132, 0.0034, word, kLettering);
    }
    // Lever that lets warm air onto the glass.
    solid.line(mm(-246, -248), mm(-246, -140), 0.0004, 0.0035, kBlack);
    solid.text(mm(-236, -194), 0.0003, 0.0046, "DEFOG", kBlack, glm::radians(90.0));
    solid.rod({glm::dvec3(mm(-246, -160), 0.0), glm::dvec3(mm(-246, -160), 0.012)}, 0.0035, kBlack, 12);
    solid.rod({glm::dvec3(mm(-246, -160), 0.012), glm::dvec3(mm(-246, -160), 0.017)}, 0.0068, kBlack, 16);
    // A hatch beside the aft panel, on two hinges.
    add_cover(solid, mm(-32, -500), mm(24, 82), 0.0002, kLightGray, 2, 4);
    for (const double y : {-450.0, -550.0}) {
        solid.rod({glm::dvec3(mm(-57, y - 18), 0.003), glm::dvec3(mm(-57, y + 18), 0.003)}, 0.0030, kMetal,
                  10);
    }
    // Right: the stick's block, covers, and the folded rest for the arm.
    solid.set_frame(f35_surface(Surface::kRightConsole));
    solid.box({mm(34, -228), 0.0}, {mm(214, -26), 0.0060}, kPlateBlack);
    for (const double x : {44.0, 204.0}) {
        for (const double y : {-218.0, -127.0, -36.0}) {
            add_screw_head(solid, mm(x, y), 0.0060, 0.0042, kFastener);
        }
    }
    solid.skin({ring({0.106, -0.128, 0.004}, {0.060, 0.0, 0.0}, {0.0, 0.074, 0.0}, 7.0, 32),
                ring({0.106, -0.128, 0.034}, {0.056, 0.0, 0.0}, {0.0, 0.070, 0.0}, 7.0, 32),
                ring({0.106, -0.128, 0.042}, {0.048, 0.0, 0.0}, {0.0, 0.060, 0.0}, 6.0, 32)},
               kPlateBlack);
    for (int i = 0; i < 4; ++i) { // Ribs beside it.
        solid.loft({{{0.190, -0.185 + 0.030 * i, 0.006}, {0.016, 0.0, 0.0}, {0.0, 0.010, 0.0}, 5.0},
                    {{0.190, -0.185 + 0.030 * i, 0.011}, {0.014, 0.0, 0.0}, {0.0, 0.008, 0.0}, 5.0}},
                   kPlateBlack, 2, 16);
    }
    add_cover(solid, mm(140, -405), mm(106, 66), 0.0002, kLightGray, 3, 2);
    add_cover(solid, mm(140, -570), mm(106, 76), 0.0002, kF35Gray, 4, 3);
    const auto bar = [&](const glm::dvec3& from, const glm::dvec3& to) {
        solid.rod({from, to}, 0.0055, kLightGray, 10);
    };
    bar({0.050, -0.275, 0.006}, {0.160, -0.275, 0.006});
    bar({0.050, -0.275, 0.006}, {0.085, -0.315, 0.062});
    bar({0.160, -0.275, 0.006}, {0.125, -0.315, 0.062});
    solid.loft({{{0.105, -0.285, 0.060}, {0.018, 0.0, 0.0}, {0.0, 0.0, 0.006}, 5.0},
                {{0.105, -0.300, 0.066}, {0.030, 0.0, 0.0}, {0.0, 0.0, 0.010}, 4.0},
                {{0.105, -0.420, 0.070}, {0.034, 0.0, 0.0}, {0.0, 0.0, 0.011}, 4.0},
                {{0.105, -0.440, 0.066}, {0.022, 0.0, 0.0}, {0.0, 0.0, 0.006}, 4.0}},
               kWeave, 3, 28);
    bar({0.085, -0.400, 0.060}, {0.085, -0.380, 0.004});
    bar({0.125, -0.400, 0.060}, {0.125, -0.380, 0.004});
}

/// A strap through these points, `across` its width there.
struct StrapPoint {
    glm::dvec3 at;
    glm::dvec3 half_width;
};
void add_strap(SolidBuilder& solid, const std::vector<StrapPoint>& path, const Paint& paint) {
    std::vector<SolidBuilder::Section> sections;
    sections.reserve(path.size());
    for (std::size_t i = 0; i < path.size(); ++i) {
        const glm::dvec3 along =
            glm::normalize(path[std::min(i + 1, path.size() - 1)].at - path[i == 0 ? 0 : i - 1].at);
        const glm::dvec3 thick = glm::normalize(glm::cross(path[i].half_width, along)) * 0.0016;
        sections.push_back({path[i].at, path[i].half_width, thick, 8.0});
    }
    solid.loft(sections, paint, 5, 16);
}

/// Martin-Baker US16E. Built where the ACES II of the others stands.
void add_martin_baker_seat(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    // The seat pan with its black side plates, rounded in front.
    solid.box({-0.222, kFloorM + 0.02, -3.13}, {0.222, 0.455, -2.72}, kSeatGray);
    const glm::dmat4 from_side(glm::dvec4(0.0, 0.0, -1.0, 0.0), glm::dvec4(0.0, 1.0, 0.0, 0.0),
                               glm::dvec4(1.0, 0.0, 0.0, 0.0), glm::dvec4(0.0, 0.0, 0.0, 1.0));
    for (const double side : {-1.0, 1.0}) {
        solid.set_frame(from_side);
        const double inner = side * 0.226;
        const double outer = side * 0.240;
        solid.plate({{2.60, kFloorM + 0.04},
                     {3.12, kFloorM + 0.04},
                     {3.165, 0.40},
                     {3.178, 0.48},
                     {3.168, 0.535},
                     {3.135, 0.572},
                     {3.085, 0.585},
                     {3.03, 0.570},
                     {2.98, 0.535},
                     {2.70, 0.545}},
                    std::min(inner, outer), std::max(inner, outer), kPlateBlack);
        for (const glm::dvec2& bolt :
             {glm::dvec2(3.14, 0.50), glm::dvec2(3.09, 0.555), glm::dvec2(3.03, 0.52),
              glm::dvec2(2.90, 0.515), glm::dvec2(2.78, 0.515)}) {
            const double face = side > 0.0 ? 0.240 : -0.2412;
            solid.cylinder(bolt, face, face + 0.0012, 0.0052, 0.0052, kMetal, 14);
        }
        solid.set_frame(glm::dmat4(1.0));
        // Thigh pads of woven cloth, higher at their front and outer edges.
        solid.loft({{{side * 0.120, 0.462, -3.158}, {0.060, 0.0, 0.0}, {0.0, 0.010, 0.0}, 2.6},
                    {{side * 0.122, 0.486, -3.146}, {0.090, side * 0.004, 0.0}, {0.0, 0.036, 0.0}, 3.2},
                    {{side * 0.121, 0.500, -3.095}, {0.100, side * 0.006, 0.0}, {0.0, 0.050, 0.0}, 3.2},
                    {{side * 0.118, 0.486, -2.980}, {0.106, side * 0.005, 0.0}, {0.0, 0.048, 0.0}, 3.0},
                    {{side * 0.114, 0.466, -2.860}, {0.110, side * 0.004, 0.0}, {0.0, 0.045, 0.0}, 3.0},
                    {{side * 0.113, 0.458, -2.760}, {0.110, 0.0, 0.0}, {0.0, 0.040, 0.0}, 3.0}},
                   kWeave, 4, 40);
    }
    // Left: box with the green and the red button, as the real one has on the side of the pan.
    solid.box({-0.262, 0.470, -2.985}, {-0.240, 0.532, -2.880}, kPlateBlack);
    for (const auto& [z, paint] :
         {std::pair{-2.955, Paint{0.02, 0.30, 0.06, 0.0, Finish::kPolymer}}, std::pair{-2.910, kCoverRed}}) {
        solid.rod({{-0.250, 0.531, z}, {-0.250, 0.540, z}}, 0.0095, kDarkMetal, 16);
        solid.rod({{-0.250, 0.540, z}, {-0.250, 0.548, z}}, 0.0078, paint, 16);
    }
    // Right: the lever that arms the seat.
    solid.box({0.2402, 0.560, -3.115}, {0.2470, 0.640, -3.090}, kPlateBlack);
    solid.box({0.2380, 0.600, -3.117}, {0.2490, 0.636, -3.088}, kLoopYellow);

    // The block between the thighs and the striped loop on it.
    solid.loft({{{0.0, 0.440, -3.165}, {0.030, 0.0, 0.0}, {0.0, 0.0, 0.022}, 5.0},
                {{0.0, 0.525, -3.150}, {0.030, 0.0, 0.0}, {0.0, 0.0, 0.024}, 5.0},
                {{0.0, 0.546, -3.144}, {0.026, 0.0, 0.0}, {0.0, 0.0, 0.020}, 4.5}},
               kDarkMetal, 3, 28);
    std::vector<glm::dvec3> loop;
    constexpr int kPieces = 30;
    for (int i = 0; i <= kPieces; ++i) {
        const double angle = glm::radians(-62.0 + 304.0 * i / kPieces);
        const double narrow = std::sin(angle) < 0.0 ? 0.80 : 1.0;
        loop.emplace_back(0.041 * narrow * std::cos(angle), 0.598 + 0.055 * std::sin(angle),
                          -3.150 + 0.14 * (0.055 * std::sin(angle)));
    }
    for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
        solid.rod({loop[i], loop[i + 1]}, 0.0068, i % 4 < 2 ? kBlack : kLoopYellow, 12);
    }

    // Round buckle that the five straps end in, lying between the thighs.
    const glm::dvec3 buckle(0.0, 0.556, -2.985);
    const glm::dvec3 up = glm::normalize(glm::dvec3(0.0, 0.90, 0.43));
    solid.set_frame(lying(buckle, up, {1.0, 0.0, 0.0}));
    std::vector<glm::dvec3> low;
    std::vector<glm::dvec3> high;
    for (int i = 0; i < 48; ++i) {
        const double angle = 2.0 * std::numbers::pi * i / 48.0;
        const double radius = 0.0330 + 0.0018 * std::cos(angle * 12.0);
        low.emplace_back(radius * std::cos(angle), radius * std::sin(angle), -0.004);
        high.emplace_back(radius * std::cos(angle), radius * std::sin(angle), 0.0120);
    }
    std::vector<glm::dvec3> top = high;
    for (glm::dvec3& point : top) {
        point = {point.x * 0.90, point.y * 0.90, 0.0150};
    }
    constexpr Paint kBuckle{0.085, 0.092, 0.110, 0.0, Finish::kMetal};
    solid.skin({low, high, top}, kBuckle);
    solid.cylinder({0.0, 0.0}, 0.0150, 0.0165, 0.0075, 0.0070, kDarkMetal, 20);
    solid.text({0.0, 0.0195}, 0.0152, 0.0040, "PUSH", kLettering);
    solid.text({0.0, -0.0145}, 0.0152, 0.0034, "TURN TO", kLettering);
    solid.text({0.0, -0.0215}, 0.0152, 0.0034, "RELEASE", kLettering);
    solid.set_frame(glm::dmat4(1.0));
    add_strap(solid, // Between the legs.
              {{{0.0, 0.535, -3.118}, {0.019, 0.0, 0.0}},
               {{0.0, 0.546, -3.075}, {0.019, 0.0, 0.0}},
               {{0.0, 0.553, -3.020}, {0.017, 0.0, 0.0}}},
              kWebbing);
    for (const double side : {-1.0, 1.0}) {
        add_strap(solid, // Around the thigh: from the buckle over the pad and down in front.
                  {{{side * 0.026, 0.556, -3.005}, {0.010, 0.0, side * -0.016}},
                   {{side * 0.070, 0.560, -3.050}, {0.014, 0.004, side * -0.014}},
                   {{side * 0.118, 0.562, -3.100}, {0.019, 0.004, side * -0.007}},
                   {{side * 0.135, 0.548, -3.143}, {0.021, 0.004, 0.0}},
                   {{side * 0.138, 0.500, -3.168}, {0.021, 0.0, 0.0}}},
                  kWebbing);
        add_strap(solid, // Across the hips.
                  {{{side * 0.028, 0.557, -2.975}, {0.004, 0.0, 0.020}},
                   {{side * 0.085, 0.551, -2.950}, {0.006, 0.0, 0.021}},
                   {{side * 0.150, 0.545, -2.905}, {0.009, 0.0, 0.020}},
                   {{side * 0.205, 0.530, -2.850}, {0.011, 0.0, 0.019}},
                   {{side * 0.222, 0.490, -2.820}, {0.011, 0.0, 0.019}}},
                  kWebbing);
        // Its adjuster.
        solid.set_frame(glm::translate(glm::dmat4(1.0), glm::dvec3(side * 0.112, 0.5510, -2.932)) *
                        glm::rotate(glm::dmat4(1.0), side * 0.52, glm::dvec3(0.0, 1.0, 0.0)));
        for (const double x : {-0.016, 0.016}) {
            solid.box({x - 0.0028, -0.001, -0.029}, {x + 0.0028, 0.0060, 0.029}, kMetal);
        }
        for (const double z : {-0.0265, 0.0265}) {
            solid.box({-0.018, -0.001, z - 0.0028}, {0.018, 0.0060, z + 0.0028}, kMetal);
        }
        solid.set_frame(glm::dmat4(1.0));
    }

    // The back along its rails, with a pad of mesh, and the box of the parachute with the headrest.
    const glm::dmat4 back = glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, 0.45, -2.80)),
                                        glm::radians(30.0), glm::dvec3(1.0, 0.0, 0.0));
    solid.set_frame(back);
    solid.box({-0.200, 0.0, 0.03}, {0.200, 0.72, 0.12}, kPlateBlack);
    solid.loft({{{0.0, 0.030, 0.012}, {0.150, 0.0, 0.0}, {0.0, 0.0, -0.012}, 3.5},
                {{0.0, 0.055, 0.002}, {0.180, 0.0, 0.0}, {0.0, 0.0, -0.036}, 3.4},
                {{0.0, 0.200, -0.008}, {0.184, 0.0, 0.0}, {0.0, 0.0, -0.046}, 3.4},
                {{0.0, 0.420, 0.000}, {0.178, 0.0, 0.0}, {0.0, 0.0, -0.040}, 3.4},
                {{0.0, 0.565, 0.006}, {0.160, 0.0, 0.0}, {0.0, 0.0, -0.032}, 3.4},
                {{0.0, 0.585, 0.014}, {0.130, 0.0, 0.0}, {0.0, 0.0, -0.012}, 3.5}},
               kWeave, 4, 40);
    solid.loft({{{0.0, 0.600, 0.050}, {0.150, 0.0, 0.0}, {0.0, 0.0, -0.060}, 7.0},
                {{0.0, 0.640, 0.045}, {0.165, 0.0, 0.0}, {0.0, 0.0, -0.078}, 7.0},
                {{0.0, 0.840, 0.040}, {0.165, 0.0, 0.0}, {0.0, 0.0, -0.082}, 7.0},
                {{0.0, 0.930, 0.055}, {0.140, 0.0, 0.0}, {0.0, 0.0, -0.062}, 7.0}},
               kPlateBlack, 3, 36);
    solid.loft({{{0.0, 0.680, -0.040}, {0.085, 0.0, 0.0}, {0.0, 0.0, -0.010}, 4.0},
                {{0.0, 0.700, -0.044}, {0.105, 0.0, 0.0}, {0.0, 0.0, -0.026}, 4.0},
                {{0.0, 0.840, -0.044}, {0.102, 0.0, 0.0}, {0.0, 0.0, -0.026}, 4.0},
                {{0.0, 0.858, -0.038}, {0.084, 0.0, 0.0}, {0.0, 0.0, -0.010}, 4.0}},
               kWeave, 3, 32);
    for (const double side : {-1.0, 1.0}) {
        solid.box({side * 0.215 - 0.014, -0.12, 0.09}, {side * 0.215 + 0.014, 0.97, 0.135}, kDarkMetal);
        add_strap(solid,
                  {{{side * 0.072, 0.690, -0.082}, {0.0225, 0.0, 0.0}},
                   {{side * 0.080, 0.610, -0.058}, {0.0225, 0.0, 0.0}},
                   {{side * 0.090, 0.450, -0.050}, {0.0225, 0.0, 0.0}},
                   {{side * 0.100, 0.300, -0.060}, {0.0225, 0.0, 0.0}},
                   {{side * 0.108, 0.150, -0.066}, {0.0225, 0.0, 0.0}},
                   {{side * 0.090, 0.095, -0.090}, {0.0225, 0.0, 0.0}}},
                  kWebbing);
        solid.box({side * 0.090 - 0.030, 0.425, -0.064}, {side * 0.090 + 0.030, 0.461, -0.054}, kMetal);
        solid.box({side * 0.090 - 0.022, 0.432, -0.066}, {side * 0.090 + 0.022, 0.454, -0.063}, kWebbing);
    }
    solid.set_frame(glm::dmat4(1.0));
}

void add_open_pedal(SolidBuilder& solid, double side) {
    solid.set_frame(
        glm::translate(glm::dmat4(1.0), glm::dvec3(side * kPedalApartM, kPedalPivotHeightM, kPedalForwardM)));
    solid.loft({{{0.0, -0.020, 0.0}, {0.020, 0.0, 0.0}, {0.0, 0.0, 0.024}, 5.0},
                {{0.0, 0.070, -0.020}, {0.016, 0.0, 0.0}, {0.0, 0.0, 0.013}, 5.0},
                {{0.0, 0.130, -0.046}, {0.030, 0.0, 0.0}, {0.0, 0.0, 0.008}, 5.0}},
               kSeatGray, 3, 24);
    // A frame of light metal with three openings, and ribs under them.
    solid.set_frame(glm::rotate(solid.frame(), glm::radians(-15.0), glm::dvec3(1.0, 0.0, 0.0)));
    constexpr double kHalf = 0.060;
    const auto upright = [&](double x, double half) {
        solid.loft({{{x, 0.085, 0.004}, {half, 0.0, 0.0}, {0.0, 0.0, 0.0065}, 4.0},
                    {{x, 0.205, 0.004}, {half, 0.0, 0.0}, {0.0, 0.0, 0.0065}, 4.0}},
                   kLightGray, 1, 20);
    };
    upright(-kHalf + 0.007, 0.007);
    upright(kHalf - 0.007, 0.007);
    upright(-0.019, 0.0045);
    upright(0.019, 0.0045);
    solid.loft({{{-kHalf, 0.208, 0.004}, {0.0, 0.009, 0.0}, {0.0, 0.0, 0.0080}, 2.6},
                {{0.0, 0.212, 0.005}, {0.0, 0.010, 0.0}, {0.0, 0.0, 0.0085}, 2.6},
                {{kHalf, 0.208, 0.004}, {0.0, 0.009, 0.0}, {0.0, 0.0, 0.0080}, 2.6}},
               kLightGray, 4, 20);
    solid.box({-kHalf, 0.050, -0.002}, {kHalf, 0.090, 0.0095}, kLightGray);
    for (int i = 0; i < 4; ++i) {
        solid.rod({{-kHalf + 0.004, 0.055 + 0.0095 * i, 0.0100}, {kHalf - 0.004, 0.055 + 0.0095 * i, 0.0100}},
                  0.0022, kMetal, 8);
    }
}

/// An arm with a wedge at its end, which is ribbed for the fingers.
void add_gear_paddle(SolidBuilder& solid) {
    solid.set_frame(f35_gear_hinge());
    solid.loft({{{0.0, 0.0, 0.0}, {0.0040, 0.0, 0.0}, {0.0, 0.0080, 0.0}, 4.0},
                {{0.0, 0.0, kGearHandleReachM - 0.026}, {0.0040, 0.0, 0.0}, {0.0, 0.0065, 0.0}, 4.0}},
               kBlack, 1, 20);
    solid.loft({{{0.0, 0.0, kGearHandleReachM - 0.030}, {0.008, 0.0, 0.0}, {0.0, 0.0090, 0.0}, 4.0},
                {{0.0, 0.0, kGearHandleReachM - 0.022}, {0.018, 0.0, 0.0}, {0.0, 0.0150, 0.0}, 4.5},
                {{0.0, 0.0, kGearHandleReachM + 0.004}, {0.021, 0.0, 0.0}, {0.0, 0.0175, 0.0}, 4.5},
                {{0.0, 0.0, kGearHandleReachM + 0.009}, {0.019, 0.0, 0.0}, {0.0, 0.0155, 0.0}, 4.0}},
               kKnobGray, 3, 32);
    for (int i = 0; i < 6; ++i) {
        const double y = -0.0115 + 0.0046 * i;
        solid.box({-0.0150, y, kGearHandleReachM + 0.0085}, {0.0150, y + 0.0020, kGearHandleReachM + 0.0102},
                  kDarkGray);
    }
}

/// A red lens on each side of the wedge.
void add_gear_paddle_light(SolidBuilder& solid, const Paint& paint) {
    solid.set_frame(f35_gear_hinge());
    for (const double side : {-1.0, 1.0}) {
        solid.rod({{side * 0.0195, 0.0, kGearHandleReachM - 0.004},
                   {side * 0.0222, 0.0, kGearHandleReachM - 0.004}},
                  0.0075, paint, 18);
    }
}

/// From where the stick of the F-16C stands to the block on this console.
glm::dmat4 stick_shift() {
    return glm::translate(glm::dmat4(1.0),
                          glm::dvec3(kConsoleInnerM + 0.106, kConsoleTopM + 0.043, kConsoleFrontM + 0.128) -
                              kStickPivotM);
}

} // namespace

glm::dmat4 f35_surface(Surface surface) {
    // Estimated from pictures. The panel is lower than that of the F-16C: with no head-up display above it,
    // the pilot sees more of the ground ahead.
    switch (surface) {
    case Surface::kPedestal:
        return turned_to({0.0, 0.818, -3.4185}, 22.0);
    case Surface::kLeftAux:
        return turned_to({-kAuxInnerM, kConsoleTopM, kConsoleFrontM}, 27.0, 14.0);
    case Surface::kRightAux:
        return turned_to({kAuxInnerM, kConsoleTopM, kConsoleFrontM}, 27.0, -14.0);
    case Surface::kLeftConsole:
        return turned_to({-kConsoleInnerM, kConsoleTopM, kConsoleFrontM}, 90.0);
    case Surface::kRightConsole:
        return turned_to({kConsoleInnerM, kConsoleTopM, kConsoleFrontM}, 90.0);
    default:
        return turned_to({0.0, 1.06, -3.5}, 18.0);
    }
}

void add_f35_structure(SolidBuilder& solid) {
    add_walls(solid);
    add_beam_fittings(solid);
    add_bow(solid);
    add_hood(solid);
    add_display_frame(solid);
    add_side_frames(solid);
    add_center_pedestal(solid);
    add_consoles(solid);
    add_martin_baker_seat(solid);
    add_pedal_rails(solid);
}

glm::dmat4 f35_gear_hinge() {
    return glm::translate(f35_surface(Surface::kLeftAux), glm::dvec3(mm(-34, 264), -0.012));
}

core::MeshData f35_part(CockpitPart part) {
    SolidBuilder solid;
    switch (part) {
    case CockpitPart::kThrottle:
        // In the slot of its housing, half way.
        solid.set_frame(f35_surface(Surface::kLeftConsole) *
                        glm::translate(glm::dmat4(1.0), glm::dvec3(mm(-115, -180), 0.0140)) *
                        glm::rotate(glm::dmat4(1.0), glm::radians(90.0), glm::dvec3(1.0, 0.0, 0.0)));
        add_sliding_throttle(solid);
        break;
    case CockpitPart::kStick:
        solid.set_frame(glm::rotate(stick_shift() * glm::translate(glm::dmat4(1.0), kStickPivotM),
                                    glm::radians(8.0), glm::dvec3(0.0, 1.0, 0.0)));
        add_square_stick_grip(solid);
        break;
    case CockpitPart::kGearHandle:
        add_gear_paddle(solid);
        add_gear_paddle_light(solid, dimmed(kRed, 0.25));
        break;
    case CockpitPart::kGearHandleLight: {
        add_gear_paddle_light(solid, paint_from(0xFF2010, kLampGlow));
        core::MeshData& mesh = solid.mesh();
        for (std::size_t i = 0; i < mesh.positions.size(); ++i) { // Over the dark one.
            mesh.positions[i] += mesh.normals[i] * 0.0004F;
        }
        break;
    }
    case CockpitPart::kPedalLeft:
        add_open_pedal(solid, -1.0);
        break;
    case CockpitPart::kPedalRight:
        add_open_pedal(solid, 1.0);
        break;
    default:
        break;
    }
    return solid.take();
}

PartPose f35_part_pose(CockpitPart part, const CockpitReadings& readings, double local_time_h) {
    const PartPose found = cockpit_part_pose(part, readings, local_time_h);
    switch (part) {
    case CockpitPart::kGearHandle:
    case CockpitPart::kGearHandleLight:
        return moved(found, f35_gear_hinge() * glm::inverse(f16c_gear_hinge()));
    case CockpitPart::kStick:
        return moved(found, stick_shift());
    default:
        return found;
    }
}

} // namespace circuit::game

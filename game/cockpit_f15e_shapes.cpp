#include "game/cockpit_f15e_shapes.h"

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
#include <string_view>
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
constexpr double kBowM = -3.50; ///< Of the canopy, as in tools/make_f15e.py.
constexpr double kThrottleMm = -66.0;

constexpr Paint kPanel{0.066, 0.070, 0.074, 0.0};       ///< Instrument panel: grey, nearly black.
constexpr Paint kConsole{0.044, 0.054, 0.070, 0.0};     ///< Blue-grey panels of the consoles.
constexpr Paint kConsoleEdge{0.100, 0.120, 0.145, 0.0}; ///< The sheet under them.
constexpr Paint kFrame{0.046, 0.046, 0.043, 0.0};       ///< Of the canopy.
constexpr Paint kWall{0.085, 0.092, 0.098, 0.0};
constexpr Paint kFloor{0.040, 0.046, 0.054, 0.0};
constexpr Paint kHood{0.030, 0.029, 0.027, 0.0, Finish::kPolymer};
constexpr Paint kDull{0.040, 0.039, 0.037, 0.0, Finish::kFlat}; ///< Lies in the sun, and must not shine.
constexpr Paint kOrange{0.58, 0.20, 0.015, 0.0, Finish::kFlat};
constexpr Paint kHandleYellow{0.68, 0.42, 0.02, 0.0, Finish::kPolymer};
constexpr Paint kPlacardRed{0.22, 0.020, 0.022, 0.0};
constexpr Paint kSilver{0.50, 0.51, 0.52, 0.0, Finish::kMetal};

/// The edge of the opening in f15e_lod0.glb; the walls are inside its skin.
constexpr std::array<TubStation, 11> kStations = {{
    {-4.10, 0.395, 0.631, 0.500},
    {-3.98, 0.427, 0.617, 0.520},
    {-3.75, 0.480, 0.585, 0.545},
    {-3.50, 0.505, 0.568, 0.548},
    {-3.25, 0.530, 0.549, 0.550},
    {-2.85, 0.551, 0.538, 0.555},
    {-2.55, 0.559, 0.541, 0.560},
    {-2.20, 0.562, 0.556, 0.565},
    {-2.00, 0.557, 0.577, 0.565},
    {-1.75, 0.550, 0.605, 0.560},
    {-1.56, 0.545, 0.628, 0.555},
}};
/// Above the edge of the opening, as far as the foot of the windshield.
constexpr std::array<DeckStation, 6> kDeck{{{-3.43, 0.520, 0.590, 0.815},
                                            {-3.75, 0.490, 0.610, 0.812},
                                            {-4.10, 0.405, 0.655, 0.800},
                                            {-4.25, 0.365, 0.668, 0.780},
                                            {-4.42, 0.283, 0.687, 0.745},
                                            {-4.68, 0.120, 0.690, 0.705}}};

/// Orange with black stripes, as what is pulled in an emergency is marked here.
void add_orange_stripes(SolidBuilder& solid, const glm::dvec2& middle, const glm::dvec2& half, double z) {
    solid.box({middle - half, 0.0}, {middle + half, z}, kOrange);
    constexpr double kPitchM = 0.0080;
    const double slant = half.y * 0.7;
    const int stripes = static_cast<int>(std::ceil((2.0 * half.x - kPitchM - slant) / (2.0 * kPitchM)));
    for (int i = 0; i < stripes; ++i) {
        const double x = -half.x + kPitchM * (1.0 + 2.0 * i);
        const double from = std::max(x - slant, -half.x + 0.0015);
        solid.line(middle + glm::dvec2(from, -half.y * (x - from) / slant),
                   middle + glm::dvec2(x + slant, half.y), z + 0.0002, kPitchM * 0.55, kBlack);
    }
}

/// A flat handle that bulges in the middle, along y, with a word down its face.
void add_pull_handle(SolidBuilder& solid, const glm::dvec2& middle, double half_m, double turn_deg,
                     const Paint& paint, std::string_view word, bool striped) {
    const glm::dmat4 before = solid.frame();
    solid.set_frame(before * glm::translate(glm::dmat4(1.0), glm::dvec3(middle, 0.0)) *
                    glm::rotate(glm::dmat4(1.0), glm::radians(turn_deg), glm::dvec3(0.0, 0.0, 1.0)));
    solid.cylinder({0.0, 0.0}, 0.0, 0.0200, 0.0075, 0.0065, kMetal, 16);
    const auto width = [&](double share) {
        return 0.0042 + 0.0062 * std::sqrt(std::max(1.0 - share * share, 0.0));
    };
    constexpr int kPieces = 7;
    for (int i = 0; i < kPieces; ++i) {
        const double a = -1.0 + 2.0 * i / kPieces;
        const double b = -1.0 + 2.0 * (i + 1) / kPieces;
        const auto at = [&](double share) {
            return ring({0.0, half_m * share, 0.0240}, {width(share), 0.0, 0.0},
                        {0.0, 0.0, width(share) * 0.75}, 2.6, 20);
        };
        solid.skin({at(a), at((a + b) / 2.0), at(b)}, striped && i % 2 == 1 ? kBlack : paint);
    }
    const double step = half_m * 1.5 / static_cast<double>(word.size());
    for (std::size_t i = 0; i < word.size(); ++i) {
        const double y = (static_cast<double>(word.size()) - 1.0) / 2.0 - static_cast<double>(i);
        solid.text({0.0, y * step}, 0.0321, step * 0.66, word.substr(i, 1), striped ? kWhite : kBlack);
    }
    solid.set_frame(before);
}

/// A grille: a frame with slats.
void add_grille(SolidBuilder& solid, const glm::dvec2& half, int slats) {
    solid.box({-half, 0.0}, {half, 0.010}, kFrame);
    solid.box({-half * 0.82, 0.0098}, {half * 0.82, 0.0104}, kBlack);
    for (int i = 0; i < slats; ++i) {
        const double y = half.y * 0.82 * (-1.0 + 2.0 * (i + 0.5) / slats);
        solid.box({-half.x * 0.82, y - 0.0012, 0.0100}, {half.x * 0.82, y + 0.0012, 0.0132}, kFrame);
    }
}

void add_walls(SolidBuilder& solid) {
    solid.set_casts_shadow(false);
    const auto profile = [](double side, const TubStation& at) {
        const double low = at.z_m > kBulkheadM - 0.01 ? at.sill_height_m - 0.10 : kFloorM;
        const double s = at.sill_half_m;
        const double h = at.sill_height_m;
        const auto point = [&](double x, double y) { return glm::dvec3(side * x, y, at.z_m); };
        return std::array<glm::dvec3, 7>{point(s - 0.003, h + 0.004),
                                         point(s - 0.030, h + 0.002),
                                         point(s - 0.037, h - 0.005),
                                         point(s - 0.033, h - 0.044),
                                         point(s - 0.006, h - 0.050),
                                         point(at.wall_half_m, low),
                                         point(0.0, low)};
    };
    for (const double side : {-1.0, 1.0}) {
        solid.set_frame(glm::dmat4(1.0));
        for (std::size_t i = 0; i + 1 < kStations.size(); ++i) {
            const auto near = profile(side, kStations.at(i));
            const auto far = profile(side, kStations.at(i + 1));
            for (std::size_t j = 0; j + 1 < near.size(); ++j) {
                solid.skin({{near.at(j), near.at(j + 1)}, {far.at(j), far.at(j + 1)}},
                           j < 4 ? kConsoleEdge : (j == 5 ? kFloor : kWall), false);
            }
        }
        for (const double z : {-3.06, -2.80, -2.52}) { // Ribs.
            const TubStation at = station_at(kStations, z);
            solid.loft({{{side * (at.wall_half_m - 0.003), kConsoleTopM, z},
                         {0.0, 0.0, 0.010},
                         {0.008, 0.0, 0.0},
                         6.0},
                        {{side * (at.sill_half_m - 0.006), at.sill_height_m - 0.050, z},
                         {0.0, 0.0, 0.010},
                         {0.010, 0.0, 0.0},
                         6.0}},
                       kWall, 2, 16);
        }
    }
    solid.set_casts_shadow(true);
    solid.box({-0.560, kFloorM, kBulkheadM}, {0.560, 0.68, kBulkheadM + 0.02}, kWall);
    const TubStation& front = kStations.front();
    solid.face({glm::dvec3(-front.wall_half_m, kFloorM, front.z_m),
                {front.wall_half_m, kFloorM, front.z_m},
                {front.sill_half_m, front.sill_height_m, front.z_m},
                {-front.sill_half_m, front.sill_height_m, front.z_m}},
               kWall);
    for (const double x : {-kPedalApartM, kPedalApartM}) { // Where the heels slide: sheet with long holes.
        solid.box({x - 0.062, kFloorM, -3.85}, {x + 0.062, kFloorM + 0.005, -3.25}, kConsoleEdge);
        for (int i = 0; i < 7; ++i) {
            for (const double off : {-0.026, 0.026}) {
                const double z = -3.79 + 0.078 * i;
                solid.skin(
                    {ring({x + off, kFloorM + 0.0046, z}, {0.0075, 0.0, 0.0}, {0.0, 0.0, -0.027}, 3.0, 20),
                     ring({x + off, kFloorM + 0.0054, z}, {0.0075, 0.0, 0.0}, {0.0, 0.0, -0.027}, 3.0, 20)},
                    kBlack);
            }
        }
    }
}

/// The frame on both sides, which lies on the sills.
void add_canopy_frame(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    solid.set_casts_shadow(false);
    for (const double side : {-1.0, 1.0}) {
        // The frame of the canopy from the bow to the rear: a deep dark beam with two rows of bolts.
        constexpr int kPieces = 18;
        const auto beam = [&](double z) {
            const TubStation at = station_at(kStations, z);
            return glm::dvec3(side * (at.sill_half_m - 0.012), at.sill_height_m + 0.052, z);
        };
        std::vector<std::vector<glm::dvec3>> rings;
        rings.reserve(kPieces + 1);
        for (int i = 0; i <= kPieces; ++i) {
            rings.push_back(ring(beam(std::lerp(kBowM + 0.02, -2.02, static_cast<double>(i) / kPieces)),
                                 {0.011, 0.0, 0.0}, {-side * 0.003, 0.042, 0.0}, 7.0, 24));
        }
        solid.skin(rings, kFrame);
        for (int i = 0; i < 20; ++i) {
            const double z = -3.42 + 0.070 * i;
            const glm::dvec3 at = beam(z) + glm::dvec3(-side * 0.0105, i % 2 == 0 ? 0.024 : -0.024, 0.0);
            solid.rod({at, at - glm::dvec3(side * 0.0060, 0.0, 0.0)}, 0.0048,
                      i % 3 == 0 ? kSilver : kFastener, 6);
        }
        // The outlet that keeps the glass clear.
        const glm::dvec3 outlet = beam(-2.93) - glm::dvec3(side * 0.0110, 0.0, 0.0);
        solid.set_frame(lying(outlet, {-side, 0.28, 0.0}, {0.0, 0.0, side}));
        add_grille(solid, {0.060, 0.038}, 6);
        add_screw_head(solid, {0.0, -0.0345}, 0.0100, 0.0050, kSilver);
        solid.set_frame(glm::dmat4(1.0));
    }
    solid.set_casts_shadow(true);
}

/// The bow between windshield and canopy: bolts, a bright handle on each side, mirrors, and a cable.
void add_bow(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    const auto on_bow = [](double angle, double in_m) {
        const double c = std::cos(angle);
        return glm::dvec3(-(0.505 - in_m) * std::copysign(std::pow(std::abs(c), 0.92), c),
                          0.568 + (0.732 - in_m) * std::pow(std::max(std::sin(angle), 0.0), 0.85), kBowM);
    };
    constexpr int kPieces = 40;
    std::vector<std::vector<glm::dvec3>> rings;
    rings.reserve(kPieces + 1);
    for (int i = 0; i <= kPieces; ++i) {
        const double angle = std::numbers::pi * i / kPieces;
        const glm::dvec3 middle = on_bow(angle, 0.004);
        const glm::dvec3 out = glm::normalize(middle - on_bow(angle, 0.05));
        // Lower over the nose, where the pilot looks out below it.
        const double deep = 0.0240 - 0.0070 * std::sin(angle);
        rings.push_back(ring(middle, {0.0, 0.0, -0.032}, out * deep, 6.0, 24));
    }
    solid.skin(rings, kFrame);
    const auto bow_face = [&](double angle) { return 0.004 + 0.0240 - 0.0070 * std::sin(angle); };
    for (int i = 2; i < 2 * kPieces - 1; ++i) {
        const double angle = std::numbers::pi * i / (2.0 * kPieces);
        const glm::dvec3 in = glm::normalize(on_bow(angle, 0.05) - on_bow(angle, 0.0));
        const glm::dvec3 at =
            on_bow(angle, bow_face(angle)) + glm::dvec3(0.0, 0.0, i % 2 == 0 ? 0.018 : -0.018);
        solid.rod({at - in * 0.001, at + in * 0.0030}, 0.0042, i % 3 == 0 ? kSilver : kFastener, 6);
    }
    for (const double side : {-1.0, 1.0}) {
        const auto angled = [&](double angle) { return side < 0.0 ? angle : std::numbers::pi - angle; };
        // The handle to pull oneself up by.
        solid.set_frame(glm::dmat4(1.0));
        const glm::dvec3 rear(0.0, 0.0, 0.026);
        const glm::dvec3 low = on_bow(angled(0.20), 0.026) + rear;
        const glm::dvec3 high = on_bow(angled(0.50), 0.026) + rear;
        const glm::dvec3 off = on_bow(angled(0.35), 0.064) - on_bow(angled(0.35), 0.026);
        solid.rod({low, low + off * 0.72 + (high - low) * 0.03, low + off + (high - low) * 0.12,
                   high + off - (high - low) * 0.12, high + off * 0.72 - (high - low) * 0.03, high},
                  0.0066, kSilver, 14);
        for (const glm::dvec3& foot : {low, high}) {
            solid.rod({foot - off * 0.10, foot + off * 0.10}, 0.0130, kFrame, 16);
        }
        // Mirror.
        const glm::dvec3 foot = on_bow(angled(0.80), 0.024);
        const glm::dvec3 middle = foot + glm::dvec3(-side * 0.026, -0.036, 0.040);
        solid.rod({foot, middle}, 0.0055, kFrame, 10);
        solid.set_frame(lying(middle, glm::normalize(kPilotEyeBodyM - middle + glm::dvec3(0.0, 0.10, 0.10)),
                              {1.0, 0.0, -side * 0.3}));
        solid.skin({ring({0.0, 0.0, -0.012}, {0.026, 0.0, 0.0}, {0.0, 0.046, 0.0}, 4.0, 36),
                    ring({0.0, 0.0, 0.000}, {0.031, 0.0, 0.0}, {0.0, 0.052, 0.0}, 4.0, 36),
                    ring({0.0, 0.0, 0.004}, {0.030, 0.0, 0.0}, {0.0, 0.051, 0.0}, 4.0, 36)},
                   kFrame);
        solid.skin({ring({0.0, 0.0, 0.0038}, {0.0280, 0.0, 0.0}, {0.0, 0.0490, 0.0}, 4.0, 36),
                    ring({0.0, 0.0, 0.0044}, {0.0280, 0.0, 0.0}, {0.0, 0.0490, 0.0}, 4.0, 36)},
                   Paint{0.14, 0.17, 0.21, 0.0, Finish::kMetal});
    }
    // A braided cable in clips, along the right half and on along the beam.
    solid.set_frame(glm::dmat4(1.0));
    std::vector<glm::dvec3> cable;
    cable.reserve(25);
    for (int i = 0; i <= 24; ++i) {
        const double angle = std::lerp(0.86 * std::numbers::pi, 0.995 * std::numbers::pi, i / 24.0);
        cable.push_back(on_bow(angle, 0.016) + glm::dvec3(0.0, 0.0, 0.038));
    }
    solid.rod(cable, 0.0058, Paint{0.060, 0.056, 0.050, 0.0, Finish::kCloth}, 10);
    for (const std::size_t i : {std::size_t{3}, std::size_t{11}, std::size_t{19}}) {
        solid.rod({cable.at(i), cable.at(i + 1)}, 0.0072, kSilver, 12);
    }
    // Lock and shoot.
    const double angle = std::numbers::pi * 0.5 + 0.46;
    const glm::dvec3 lights = on_bow(angle, 0.040) + glm::dvec3(0.0, 0.0, 0.020);
    solid.set_frame(lying(lights, kPilotEyeBodyM - lights, {1.0, -0.30, 0.0}));
    solid.box({-0.016, -0.011, -0.014}, {0.016, 0.011, 0.004}, kFrame);
    for (const auto& [y, word] : {std::pair{0.0050, "LOCK"}, std::pair{-0.0050, "SHOOT"}}) {
        solid.box({-0.013, y - 0.0044, 0.0035}, {0.013, y + 0.0044, 0.0050}, kBlack);
        solid.text({0.0, y}, 0.0052, 0.0034, word, dimmed(kLettering, 0.35));
    }
}

/// What is on the sills in front and at the sides: canopy handles, map cases, a data plate.
void add_side_fittings(SolidBuilder& solid) {
    // Canopy jettison, under the left sill behind the instrument panel: a thick yellow handle with black
    // bands.
    solid.set_frame(glm::dmat4(1.0));
    const glm::dvec3 foot(-0.440, 0.780, -3.420);
    const glm::dvec3 head(-0.412, 0.838, -3.400);
    solid.rod({foot, head}, 0.0100, kDarkMetal, 14);
    const glm::dvec3 along(0.72, 0.10, 0.28);
    const glm::dvec3 up = glm::normalize(glm::cross(along, glm::dvec3(0.0, 0.0, -1.0)));
    const glm::dvec3 deep = glm::normalize(glm::cross(up, along));
    const auto knob = [&](double share) {
        const double size = 0.0185 * std::sqrt(std::max(1.0 - std::pow(std::abs(share), 3.0) * 0.72, 0.0));
        return ring(head + glm::normalize(along) * 0.0430 * share, deep * size, up * size * 1.15, 2.4, 24);
    };
    constexpr int kBands = 9;
    for (int i = 0; i < kBands; ++i) {
        const double a = -1.0 + 2.0 * i / kBands;
        const double b = -1.0 + 2.0 * (i + 1) / kBands;
        solid.skin({knob(a), knob((a + b) / 2.0), knob(b)}, i % 2 == 0 ? kHandleYellow : kBlack);
    }
    // Three cases for maps on the right, a mirror of bare metal on the middle one.
    solid.set_frame(lying({0.400, 0.836, -3.455}, {-0.42, 0.45, 1.0}, {1.0, 0.0, 0.42}));
    for (int i = -1; i <= 1; ++i) {
        const double x = 0.044 * i;
        solid.box({x - 0.0205, -0.040, -0.020}, {x + 0.0205, 0.040, 0.004}, kFrame);
        solid.box({x - 0.0180, -0.037, 0.0038}, {x + 0.0180, 0.037, 0.0056},
                  i == 0 ? Paint{0.34, 0.35, 0.36, 0.0, Finish::kMetal} : kFrame);
        if (i != 0) {
            solid.cylinder({x, -0.006}, 0.0056, 0.0078, 0.0050, 0.0042, kSilver, 14);
        }
    }
    // The handle of the canopy below the right sill, with its words in white on red.
    const TubStation at = station_at(kStations, -2.75);
    const double face = at.sill_half_m - 0.0372;
    solid.set_frame(lying({face, at.sill_height_m - 0.024, -2.75}, {-1.0, 0.12, 0.0}, {0.05, 0.0, 1.0}));
    solid.box({-0.155, -0.0165, 0.0}, {0.155, 0.0165, 0.0014}, kPlacardRed);
    solid.text({0.0, 0.0090}, 0.0016, 0.0050, "CAUTION  DO NOT OPERATE ABOVE 60 KNOTS", kLettering);
    solid.text({-0.098, -0.0015}, 0.0016, 0.0046, "CANOPY CONTROL", kLettering);
    for (const auto& [x, word] : {std::pair{-0.035, "LOCKED"}, std::pair{0.030, "DN"},
                                  std::pair{0.080, "HOLD"}, std::pair{0.130, "UP"}}) {
        solid.text({x, -0.0030}, 0.0016, 0.0044, word, kLettering);
        solid.cylinder({x, -0.0110}, 0.0014, 0.0017, 0.0018, 0.0018, kLettering, 10);
    }
    solid.set_frame(glm::dmat4(1.0));
    const double x = face - 0.018;
    solid.rod({{x + 0.010, 0.500, -2.660}, {x, 0.502, -2.720}, {x - 0.006, 0.504, -2.840}}, 0.0068, kSilver,
              14);
    solid.loft({{{x - 0.007, 0.505, -2.832}, {0.007, 0.0, 0.0}, {0.0, 0.007, 0.0}, 2.0},
                {{x - 0.008, 0.506, -2.850}, {0.0145, 0.0, 0.0}, {0.0, 0.0145, 0.0}, 2.0},
                {{x - 0.009, 0.506, -2.868}, {0.0080, 0.0, 0.0}, {0.0, 0.0080, 0.0}, 2.0}},
               kSilver, 5, 20);
    // Left: what the plate says can only be read from close by. Red covers over two switches on the wall.
    const TubStation left = station_at(kStations, -3.12);
    solid.set_frame(lying({-left.sill_half_m + 0.0372, left.sill_height_m - 0.024, -3.12}, {1.0, 0.12, 0.0},
                          {0.05, 0.0, -1.0}));
    solid.box({-0.046, -0.0160, 0.0}, {0.046, 0.0160, 0.0008}, kPlateBlack);
    for (int i = 0; i < 4; ++i) {
        solid.line({-0.040, 0.0105 - 0.0070 * i}, {0.036 - 0.011 * i, 0.0105 - 0.0070 * i}, 0.0010, 0.0016,
                   dimmed(kLettering, 0.45));
    }
    for (const auto& [z, word] : {std::pair{-2.965, "FLYUP"}, std::pair{-2.690, "V MAX"}}) {
        const TubStation wall = station_at(kStations, z);
        solid.set_frame(lying({-wall.sill_half_m + 0.0372, wall.sill_height_m - 0.022, z}, {1.0, 0.12, 0.0},
                              {0.0, 0.0, -1.0}));
        solid.box({-0.0100, -0.0150, 0.0}, {0.0100, 0.0130, 0.0130}, kCoverRed);
        solid.text({0.026, 0.0}, 0.0004, 0.0044, word, kLettering);
    }
}

void add_panel(SolidBuilder& solid) {
    const glm::dmat4 main = f15_surface(Surface::kMain);
    solid.set_frame(main);
    solid.plate({mm(-318, -352), mm(-84, -352), mm(-84, -200), mm(84, -200), mm(84, -352), mm(318, -352),
                 mm(318, -120), mm(300, -60), mm(262, -30), mm(120, -2), mm(-120, -2), mm(-262, -30),
                 mm(-300, -60), mm(-318, -120)},
                -0.012, 0.0, kPanel);
    // Nearly flat over the displays, with shoulders, and steep at the sides.
    add_smooth_hood(solid, main,
                    std::array<glm::dvec2, 12>{mm(-336, -262), mm(-337, -200), mm(-326, -118), mm(-309, -54),
                                               mm(-268, -20), mm(-112, 11), mm(112, 11), mm(268, -20),
                                               mm(309, -54), mm(326, -118), mm(337, -200), mm(336, -262)},
                    mm(0, -170), kHood,
                    std::array<HoodArch, 5>{{{-3.62, 0.420, 0.690, 1.050, 3.0},
                                             {-3.84, 0.365, 0.700, 0.960, 2.7},
                                             {-4.06, 0.290, 0.710, 0.880, 2.4},
                                             {-4.28, 0.180, 0.700, 0.800, 2.1},
                                             {-4.44, 0.040, 0.700, 0.735, 2.0}}});
    solid.set_frame(main);
    for (const double side : {-1.0, 1.0}) {
        // The light plates beside the displays, bolted on.
        solid.box({mm(side < 0.0 ? -318 : 276, -246), 0.0}, {mm(side < 0.0 ? -276 : 318, -104), 0.0016},
                  kPanel);
        for (const auto& [x, y] :
             {std::pair{281.0, -109.0}, std::pair{313.0, -109.0}, std::pair{281.0, -241.0},
              std::pair{313.0, -241.0}, std::pair{92.0, -210.0}, std::pair{92.0, -340.0},
              std::pair{230.0, -30.0}, std::pair{100.0, -12.0}}) {
            add_screw_head(solid, mm(side * x, y), 0.0016, 0.0036, kFastener);
        }
    }
    for (const RoundInstrument& instrument : kF15Dials) {
        add_instrument_case(solid, instrument);
    }
    // The ring around the button for emergency jettison, on its stripes.
    add_orange_stripes(solid, mm(-133, -325), mm(23, 22), 0.0020);
    solid.set_frame(main * glm::translate(glm::dmat4(1.0), glm::dvec3(mm(-133, -323), 0.0)));
    solid.turned(
        std::array<glm::dvec2, 5>{
            {{0.0190, 0.0}, {0.0190, 0.0130}, {0.0170, 0.0150}, {0.0150, 0.0140}, {0.0145, 0.0020}}},
        kOrange, 36);
    // Extinguisher switch on its stripes, and the pressure of the three hydraulic systems.
    solid.set_frame(main);
    add_orange_stripes(solid, mm(-297, -127), mm(18, 16), 0.0024);
    add_dial(solid, mm(297, -172), 0.0150, "UTIL", {"0", "1", "2", "3", "4"}, -120.0, 120.0, 60.0);
    add_dial(solid, mm(286.5, -213), 0.0092, "", {"0", "", "4"}, -120.0, 120.0, 60.0);
    add_dial(solid, mm(307.5, -213), 0.0092, "", {"0", "", "4"}, -120.0, 120.0, 60.0);
    solid.text(mm(286.5, -199), 0.0018, 0.0030, "PC1", kLettering);
    solid.text(mm(307.5, -199), 0.0018, 0.0030, "PC2", kLettering);
    // The up-front control: a deep box that stands out from the panel, with air slots at its sides.
    solid.set_frame(f15_surface(Surface::kIcp));
    solid.box({mm(-87, -134), -0.066}, {mm(87, 2), -0.0005}, kPlateBlack);
    solid.box({mm(-93, 4), -0.300}, {mm(93, 13), -0.020}, kHood);
    solid.box({mm(-90, 1), -0.066}, {mm(90, 9), 0.0030}, kPanel);
    for (const double side : {-1.0, 1.0}) {
        for (int i = 0; i < 6; ++i) {
            const double y = -0.020 - 0.007 * i;
            solid.box({std::min(side * 0.0865, side * 0.0876), y - 0.0016, -0.050},
                      {std::max(side * 0.0865, side * 0.0876), y + 0.0016, -0.020}, kBlack);
        }
        // Clamps that hold it.
        solid.cylinder({side * 0.082, 0.005}, 0.0030, 0.0070, 0.0042, 0.0036, kSilver, 12);
    }
}

/// The panels at the knees.
void add_side_panels(SolidBuilder& solid) {
    for (const double side : {-1.0, 1.0}) {
        const glm::dmat4 frame = f15_surface(side < 0.0 ? Surface::kLeftAux : Surface::kRightAux);
        solid.set_frame(frame);
        std::vector<glm::dvec2> outline{
            mm(0, 0),  mm(side * 268, 0), mm(side * 258, 100), mm(side * 232, 210), mm(side * 204, 330),
            mm(0, 330)};
        if (side < 0.0) {
            std::ranges::reverse(outline);
        }
        solid.plate(outline, -0.012, 0.0, kPanel);
        solid.rod({glm::dvec3(side * 0.001, 0.0, -0.003), {side * 0.001, 0.330, -0.003}}, 0.0050, kPanel, 12);
        for (const auto& [x, y] : {std::pair{8.0, 14.0}, std::pair{8.0, 180.0}, std::pair{240.0, 14.0},
                                   std::pair{196.0, 320.0}, std::pair{130.0, 14.0}}) {
            add_screw_head(solid, mm(side * x, y), 0.0, 0.0040, kFastener);
        }
        solid.set_frame(glm::dmat4(1.0));
        const glm::dvec3 top(frame * glm::dvec4(0.0, 0.330, 0.0, 1.0));
        const double inner = side * kConsoleInnerM;
        solid.face({glm::dvec3(inner, kFloorM, kConsoleFrontM),
                    {inner, kConsoleTopM, kConsoleFrontM},
                    {inner, top.y, top.z},
                    {inner, kFloorM, top.z - 0.03}},
                   kPanel);
        solid.face({glm::dvec3(inner, top.y, top.z),
                    {side * 0.466, top.y, top.z},
                    {side * 0.430, 0.815, -3.44},
                    {inner, 0.815, -3.44}},
                   kDull);
        for (const double y : {0.32, 0.42, 0.52, 0.62}) { // Bolts along the inner side.
            const double z = kConsoleFrontM - 0.02 - std::max(y - kConsoleTopM, 0.0) * 0.65;
            solid.rod({{inner, y, z}, {inner - side * 0.002, y, z}}, 0.0042, kFastener, 8);
        }
    }
    // Left: the slot of the gear handle, the handle that lowers the gear in an emergency, and the pitch
    // ratio.
    solid.set_frame(f15_surface(Surface::kLeftAux));
    solid.box({mm(-107, 216), 0.0024}, {mm(-93, 286), 0.0032}, kBlack);
    add_dial(solid, mm(-30, 293), 0.0165, "RATIO", {"0", "", ".4", "", ".8", "1"}, -130.0, 130.0, 118.0);
    add_orange_stripes(solid, mm(-196, 150), mm(20, 30), 0.0020);
    add_pull_handle(solid, mm(-196, 150), 0.034, 18.0, kHandleYellow, "PULL", true);
    solid.text(mm(-196, 189), 0.0004, 0.0038, "EMERG", kLettering);
    solid.text(mm(-196, 183), 0.0004, 0.0038, "LDG GR", kLettering);
    add_cover(solid, mm(-72, 92), mm(58, 66), 0.0006, kPanel, 3, 3);
    add_cover(solid, mm(-196, 62), mm(44, 38), 0.0006, kPanel, 2, 2);
    // Right: the handle of the starter, and the one that lets the air out of the cockpit.
    solid.set_frame(f15_surface(Surface::kRightAux));
    solid.box({mm(20, 226), 0.0020}, {mm(56, 306), 0.0028}, kPlateBlack);
    add_pull_handle(solid, mm(40, 266), 0.030, 0.0, kSilver, "PULL", false);
    add_orange_stripes(solid, mm(212, 200), mm(18, 24), 0.0020);
    solid.box({mm(200, 194), 0.0018}, {mm(224, 216), 0.0026}, kPlateBlack);
    solid.text(mm(212, 211), 0.0030, 0.0034, "TURN", kLettering);
    solid.text(mm(212, 199), 0.0030, 0.0034, "PULL", kLettering);
    add_pull_handle(solid, mm(222, 146), 0.032, 12.0, kHandleYellow, "VENT", true);
    add_cover(solid, mm(72, 92), mm(58, 66), 0.0006, kPanel, 3, 3);
    add_cover(solid, mm(176, 72), mm(38, 48), 0.0006, kPanel, 2, 2);
}

/// Between the legs: the housing of the colour display, handles and breakers below it, and the boot of the
/// stick.
void add_center(SolidBuilder& solid) {
    solid.set_frame(f15_surface(Surface::kPedestal));
    solid.box({mm(-84, -196), -0.060}, {mm(84, -4), -0.0005}, kPanel);
    solid.set_frame(glm::dmat4(1.0));
    solid.skin({ring({0.0, 0.760, -3.505}, {0.082, 0.0, 0.0}, {0.0, 0.0, 0.034}, 9.0),
                ring({0.0, 0.470, -3.560}, {0.082, 0.0, 0.0}, {0.0, 0.0, 0.034}, 9.0),
                ring({0.0, kFloorM, -3.580}, {0.090, 0.0, 0.0}, {0.0, 0.0, 0.050}, 9.0)},
               kPanel);
    solid.set_frame(turned_to({0.0, 0.600, -3.497}, -11.0));
    solid.box({mm(-78, 14), 0.0}, {mm(78, 84), 0.0030}, kPlateBlack);
    solid.box({mm(-74, 66), 0.0028}, {mm(-26, 80), 0.0036}, kOrange);
    solid.text(mm(-50, 73), 0.0038, 0.0040, "EMERG BK STEER", kBlack);
    add_pull_handle(solid, mm(-50, 42), 0.022, 90.0, kHandleYellow, "", true);
    solid.cylinder(mm(50, 44), 0.0030, 0.0200, 0.0060, 0.0060, kMetal, 14);
    solid.cylinder(mm(50, 44), 0.0180, 0.0270, 0.0140, 0.0125, kSilver, 24);
    solid.text(mm(50, 44), 0.0272, 0.0042, "PULL", kBlack);
    solid.text(mm(50, 74), 0.0032, 0.0034, "RUD PED ADJ", kLettering);
    const auto breaker = [&](const glm::dvec2& at) {
        solid.cylinder(at, 0.0030, 0.0042, 0.0042, 0.0042, kMetal, 6);
        solid.cylinder(at, 0.0042, 0.0092, 0.0030, 0.0027, kBlack, 12);
    };
    for (int row = 0; row < 4; ++row) {
        breaker(mm(-6, 72 - 15 * row));
        breaker(mm(8, 72 - 15 * row));
        solid.text(mm(-18, 72 - 15 * row), 0.0032, 0.0026, "AFCS", kLettering);
        solid.text(mm(20, 72 - 15 * row), 0.0032, 0.0026, row < 3 ? "ESS" : "FLAP", kLettering);
    }
    // Air outlets for the feet between two rows of breakers.
    solid.box({mm(-78, -84), 0.0}, {mm(78, 10), 0.0030}, kPanel);
    solid.box({mm(-44, -78), 0.0028}, {mm(44, 4), 0.0034}, kBlack);
    for (int i = 0; i < 5; ++i) {
        const double y = -0.071 + 0.0168 * i;
        solid.box({-0.042, y - 0.0016, 0.0030}, {0.042, y + 0.0054, 0.0100}, kFrame);
    }
    constexpr std::array<std::string_view, 5> kLeft{"LG", "NWS", "BRK", "PITOT", "HEAT"};
    for (std::size_t i = 0; i < kLeft.size(); ++i) {
        const double y = 2.0 - 18.0 * static_cast<double>(i);
        breaker(mm(-54, y));
        breaker(mm(54, y));
        solid.text(mm(-67, y), 0.0032, 0.0028, kLeft.at(i), kLettering);
        solid.text(mm(67, y), 0.0032, 0.0028, "AFCS", kLettering);
    }
    // The box that feels the force on the stick stands on the floor.
    solid.set_frame(glm::dmat4(1.0));
    solid.skin({ring({0.0, kFloorM, -3.310}, {0.084, 0.0, 0.0}, {0.0, 0.0, 0.084}, 6.0),
                ring({0.0, kFloorM + 0.012, -3.310}, {0.078, 0.0, 0.0}, {0.0, 0.0, 0.078}, 6.0)},
               kConsoleEdge);
    solid.skin({ring({0.0, kFloorM + 0.010, -3.310}, {0.064, 0.0, 0.0}, {0.0, 0.0, 0.064}, 4.0),
                ring({0.0, kFloorM + 0.050, -3.310}, {0.030, 0.0, 0.0}, {0.0, 0.0, 0.030})},
               kRubber);
}

void add_consoles(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    for (const double side : {-1.0, 1.0}) {
        const double inner = side * kConsoleInnerM;
        const double outer = side * 0.552;
        solid.set_frame(glm::dmat4(1.0));
        solid.box({std::min(inner, outer), kFloorM, kConsoleFrontM},
                  {std::max(inner, outer), kConsoleTopM, kConsoleRearM}, kConsoleEdge);
        solid.box({std::min(inner, outer), kFloorM, kConsoleRearM},
                  {std::max(inner, outer), kConsoleTopM + 0.04, kBulkheadM}, kWall);
        solid.rod(
            {{inner, kConsoleTopM - 0.005, kConsoleFrontM}, {inner, kConsoleTopM - 0.005, kConsoleRearM}},
            0.0060, kConsoleEdge, 12);
        for (int i = 0; i < 11; ++i) {
            const double z = kConsoleFrontM + 0.035 + 0.078 * i;
            solid.rod({{inner, 0.446, z}, {inner - side * 0.0016, 0.446, z}}, 0.0034, kFastener, 8);
        }
        solid.set_frame(f15_surface(side < 0.0 ? Surface::kLeftConsole : Surface::kRightConsole));
        solid.box({std::min(side * 0.008, side * 0.280), -0.845, 0.0},
                  {std::max(side * 0.008, side * 0.280), -0.004, 0.0006}, kPlateBlack);
    }
    // Left: the quadrant rises in the middle like a flat arch, with brushes in both slots.
    solid.set_frame(f15_surface(Surface::kLeftConsole));
    const double x = kThrottleMm;
    solid.box({mm(x - 56, -368), 0.0}, {mm(x + 54, -74), 0.0060}, kPlateBlack);
    for (const double lever : {x - 26.0, x + 26.0}) {
        solid.box({mm(lever - 13.0, -356), 0.0058}, {mm(lever + 13.0, -86), 0.0064}, kBlack);
        for (int i = 0; i < 54; ++i) { // Bristles.
            const double y = -354.0 + 5.0 * i;
            for (const double edge : {-1.0, 1.0}) {
                solid.line(mm(lever + edge * 12.5, y), mm(lever + edge * 1.0, y + 1.6 * edge), 0.0078, 0.0018,
                           i % 3 == 0 ? kKnobGray : kDarkGray);
            }
        }
    }
    solid.box({mm(x - 11, -356), 0.0060}, {mm(x + 11, -86), 0.0100}, kDarkGray);
    for (const auto& [y, word] : {std::pair{-112.0, "MAX"}, std::pair{-192.0, "MIL"},
                                  std::pair{-302.0, "IDLE"}, std::pair{-346.0, "OFF"}}) {
        solid.text(mm(x, y), 0.0102, 0.0036, word, kLettering);
    }
    solid.text(mm(x + 47.5, -168), 0.0062, 0.0032, "FRICTION LEVER", kLettering, glm::radians(90.0));
    solid.text(mm(x - 48.0, -168), 0.0062, 0.0032, "RUDDER TRIM", kLettering, glm::radians(90.0));
    for (const double corner : {x - 50.0, x + 49.0}) {
        for (const double y : {-362.0, -222.0, -80.0}) {
            add_screw_head(solid, mm(corner, y), 0.0060, 0.0034, kFastener);
        }
    }
    add_cover(solid, mm(-202, -226), mm(74, 34), 0.0006, kConsole, 4, 2);
    add_cover(solid, mm(-68, -622), mm(56, 48), 0.0006, kConsole, 3, 3);
    add_cover(solid, mm(-202, -700), mm(74, 46), 0.0006, kConsole, 4, 3);
    // The lamps of the ground power test behind a wire mesh.
    solid.box({mm(-240, -500), 0.0006}, {mm(-164, -424), 0.0036}, kConsole);
    solid.box({mm(-232, -492), 0.0034}, {mm(-172, -432), 0.0042}, kBlack);
    for (int i = 0; i < 9; ++i) {
        const double y = -489.0 + 6.8 * i;
        solid.line(mm(-231, y), mm(-173, y), 0.0044, 0.0012, kHandleYellow);
    }
    // Where the suit gets its air.
    solid.set_frame(f15_surface(Surface::kLeftConsole));
    solid.cylinder(mm(-66, -716), 0.0006, 0.0090, 0.0300, 0.0270, kConsoleEdge, 32);
    solid.cylinder(mm(-66, -716), 0.0090, 0.0180, 0.0170, 0.0150, kSilver, 28);
    // Right: covers full of rivets, a hatch, and the hose of the mask in a coil with its bottle.
    solid.set_frame(f15_surface(Surface::kRightConsole));
    add_cover(solid, mm(72, -262), mm(60, 48), 0.0006, kConsole, 4, 4);
    add_cover(solid, mm(72, -500), mm(60, 74), 0.0006, kConsole, 4, 4);
    add_cover(solid, mm(208, -424), mm(68, 66), 0.0006, kConsole, 4, 4);
    solid.box({mm(36, -412), 0.0006}, {mm(108, -322), 0.0040}, kConsoleEdge);
    solid.box({mm(44, -404), 0.0038}, {mm(100, -330), 0.0060}, kConsole);
    solid.cylinder(mm(72, -367), 0.0060, 0.0064, 0.0070, 0.0070, kBlack, 20);
    for (const double cx : {41.0, 103.0}) {
        for (const double cy : {-407.0, -327.0}) {
            solid.cylinder(mm(cx, cy), 0.0040, 0.0070, 0.0042, 0.0038, kSilver, 6);
        }
    }
    solid.box({mm(20, -840), 0.0}, {mm(274, -590), 0.0120}, kDull);
    std::vector<glm::dvec3> hose;
    constexpr int kTurn = 20;
    hose.reserve(kTurn * 2 + 12);
    hose.emplace_back(0.070, -0.520, 0.010);
    hose.emplace_back(0.064, -0.560, 0.036);
    for (int i = 0; i <= kTurn * 2; ++i) {
        const double share = static_cast<double>(i) / (kTurn * 2);
        const double angle = std::numbers::pi - 4.0 * std::numbers::pi * share;
        const double radius = std::lerp(0.086, 0.066, share);
        hose.emplace_back(0.152 + radius * std::cos(angle), -0.690 + radius * std::sin(angle),
                          0.030 + 0.022 * share);
    }
    hose.emplace_back(0.040, -0.740, 0.070);
    solid.rod(hose, 0.0150, kHose, 14);
    for (std::size_t i = 2; i + 1 < hose.size(); ++i) { // Its ribs.
        const glm::dvec3 middle = glm::mix(hose.at(i), hose.at(i + 1), 0.5);
        const glm::dvec3 step = glm::normalize(hose.at(i + 1) - hose.at(i)) * 0.0035;
        solid.rod({middle - step, middle + step}, 0.0168, kHose, 14);
    }
    solid.cylinder(mm(252, -812), 0.0120, 0.0900, 0.0230, 0.0230, kBlack, 28);
    solid.cylinder(mm(252, -812), 0.0900, 0.1000, 0.0230, 0.0150, kDarkGray, 28);
}

// The lights of the gear are over its handle.
struct GearLight {
    glm::dvec2 at_mm;
    std::string_view word;
};
constexpr std::array<GearLight, 3> kGearLights{
    {{{-92.0, 308.0}, "NOSE"}, {{-103.5, 297.0}, "LEFT"}, {{-80.5, 297.0}, "RIGHT"}}};

void add_gear_lights(SolidBuilder& solid, bool lit) {
    solid.set_frame(f15_surface(Surface::kLeftAux));
    for (const GearLight& light : kGearLights) {
        const glm::dvec2 middle = light.at_mm * 0.001;
        const glm::dvec2 half = mm(10.0, 4.6);
        if (lit) {
            solid.box({middle - half + 0.0010, 0.0050}, {middle + half - 0.0010, 0.0056},
                      paint_from(0x28D848, kLampGlow));
            solid.text(middle, 0.0058, 0.0032, light.word, kBlack);
        } else {
            solid.box({middle - half, 0.0}, {middle + half, 0.0048}, kBlack);
            solid.text(middle, 0.0050, 0.0032, light.word, dimmed(kLettering, 0.45));
        }
    }
}

} // namespace

glm::dmat4 f15_surface(Surface surface) {
    if (surface == Surface::kPedestal) {
        // The colour display hangs between the knees, more upright than in the others: the stick needs room.
        return turned_to({0.0, 0.930, -3.458}, 14.0);
    }
    return body_from_surface(surface);
}

void add_f15_structure(SolidBuilder& solid, const HudGlass& glass) {
    add_walls(solid);
    add_side_fittings(solid);
    add_panel(solid);
    add_deck(solid, kDeck);
    add_combiner(solid, glass);
    add_side_panels(solid);
    add_center(solid);
    add_consoles(solid);
    add_gear_lights(solid, false);
    add_seat(solid, SeatHandles::kSides);
    add_pedal_rails(solid);
}

void add_f15_canopy(SolidBuilder& solid) {
    add_canopy_frame(solid);
    add_bow(solid);
}

glm::dmat4 f15_gear_hinge() {
    return glm::translate(f15_surface(Surface::kLeftAux), glm::dvec3(mm(-100, 251), -0.012));
}

core::MeshData f15_part(CockpitPart part) {
    SolidBuilder solid;
    switch (part) {
    case CockpitPart::kThrottle:
        solid.set_frame(f15_surface(Surface::kLeftConsole) *
                        glm::translate(glm::dmat4(1.0), glm::dvec3(mm(kThrottleMm, -222), 0.0085)) *
                        glm::rotate(glm::dmat4(1.0), glm::radians(90.0), glm::dvec3(1.0, 0.0, 0.0)));
        add_barrel_throttles(solid, 0.052);
        return solid.take();
    case CockpitPart::kStick:
        return center_stick();
    case CockpitPart::kGearHandle:
    case CockpitPart::kGearHandleLight:
        return moved(cockpit_part(part), f15_gear_hinge() * glm::inverse(f16c_gear_hinge()));
    case CockpitPart::kGearLights:
        add_gear_lights(solid, true);
        return solid.take();
    default:
        return cockpit_part(part);
    }
}

PartPose f15_part_pose(CockpitPart part, const CockpitReadings& readings, double local_time_h) {
    switch (part) {
    case CockpitPart::kGearHandle:
    case CockpitPart::kGearHandleLight:
        return moved(cockpit_part_pose(part, readings, local_time_h),
                     f15_gear_hinge() * glm::inverse(f16c_gear_hinge()));
    case CockpitPart::kStick:
        return center_stick_pose(readings);
    default:
        return cockpit_part_pose(part, readings, local_time_h);
    }
}

} // namespace circuit::game

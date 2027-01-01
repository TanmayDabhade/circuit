#include "game/cockpit_f22a_shapes.h"

#include "game/cockpit_fittings.h"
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
constexpr double kAuxFrontM = -3.25; ///< Foot of the two low panels in front of the consoles.
constexpr double kBulkheadM = -2.15;
constexpr double kThrottleMm = -69.0; ///< Its middle on the left console: beside the seat.

// The whole cockpit is nearly black, with a touch of blue.
constexpr Paint kHull{0.030, 0.032, 0.036, 0.0};
constexpr Paint kConsole{0.040, 0.044, 0.051, 0.0};
constexpr Paint kCoverPlate{0.050, 0.054, 0.061, 0.0};
constexpr Paint kBeam{0.020, 0.021, 0.023, 0.0};
constexpr Paint kCarpet{0.012, 0.013, 0.015, 0.0, Finish::kCloth};
constexpr Paint kPost{0.014, 0.014, 0.015, 0.0, Finish::kPolymer};
constexpr Paint kTube{0.050, 0.052, 0.055, 0.0, Finish::kPolymer};
constexpr Paint kHazardYellow{0.62, 0.48, 0.02, 0.0, Finish::kFlat};

/// The edge of the opening in f22a_lod0.glb; the walls are inside its skin.
constexpr std::array<TubStation, 11> kStations = {{
    {-4.10, 0.230, 0.721, 0.330},
    {-4.00, 0.300, 0.696, 0.380},
    {-3.75, 0.375, 0.690, 0.450},
    {-3.50, 0.450, 0.675, 0.520},
    {-3.25, 0.465, 0.714, 0.560},
    {-2.85, 0.490, 0.767, 0.560},
    {-2.55, 0.481, 0.824, 0.560},
    {-2.20, 0.470, 0.878, 0.560},
    {-2.00, 0.421, 0.947, 0.450},
    {-1.75, 0.360, 1.024, 0.400},
    {-1.45, 0.040, 1.200, 0.100},
}};

/// From the instrument panel to the front edge of the canopy, a little above the edge of the opening.
constexpr std::array<DeckStation, 5> kDeck{{{-3.43, 0.452, 0.690, 0.80},
                                            {-3.70, 0.386, 0.700, 0.80},
                                            {-3.98, 0.312, 0.712, 0.79},
                                            {-4.25, 0.130, 0.752, 0.775},
                                            {-4.42, 0.004, 0.735, 0.74}}};

/// Walls with a deep beam along the edge of the canopy. The beam has large holes that make it lighter.
void add_walls(SolidBuilder& solid) {
    solid.set_casts_shadow(false);
    const auto profile = [](double side, const TubStation& at) {
        const double in = std::min(1.0, at.sill_half_m / 0.30);
        const double low = at.z_m > kBulkheadM - 0.01 ? at.sill_height_m - 0.11 : kFloorM;
        const double s = at.sill_half_m;
        const double h = at.sill_height_m;
        const auto point = [&](double x, double y) { return glm::dvec3(side * x, y, at.z_m); };
        return std::array<glm::dvec3, 8>{
            point(s - 0.003, h + 0.004),      point(s - 0.022 * in, h + 0.003),
            point(s - 0.034 * in, h - 0.006), point(s - 0.030 * in, h - 0.090),
            point(s - 0.008 * in, h - 0.098), point(at.wall_half_m, std::max(low, 0.52)),
            point(at.wall_half_m, low),       point(0.0, low)};
    };
    for (const double side : {-1.0, 1.0}) {
        solid.set_frame(glm::dmat4(1.0));
        for (std::size_t i = 0; i + 1 < kStations.size(); ++i) {
            const auto near = profile(side, kStations.at(i));
            const auto far = profile(side, kStations.at(i + 1));
            for (std::size_t j = 0; j + 1 < near.size(); ++j) {
                solid.skin({{near.at(j), near.at(j + 1)}, {far.at(j), far.at(j + 1)}},
                           j < 4 ? kBeam : (j == 6 ? kCarpet : kHull), false);
            }
        }
        for (int i = 0; i < 11; ++i) {
            const double z = -3.36 + 0.118 * i;
            const TubStation at = station_at(kStations, z);
            const TubStation next = station_at(kStations, z + 0.05);
            const glm::dvec3 along(side * (next.sill_half_m - at.sill_half_m),
                                   next.sill_height_m - at.sill_height_m, 0.05);
            const glm::dvec3 out = glm::normalize(glm::cross(along, glm::dvec3(0.0, side, 0.0)));
            solid.set_frame(
                lying({side * (at.sill_half_m - 0.0325), at.sill_height_m - 0.050, z}, out, along * side));
            solid.turned(
                std::array<glm::dvec2, 4>{{{0.0300, 0.0}, {0.0290, 0.0022}, {0.0255, 0.0022}, {0.0245, 0.0}}},
                kHull, 28);
            solid.cylinder({0.0, 0.0}, 0.0, 0.0006, 0.0250, 0.0250, kBlack, 28);
            for (const double x : {-0.046, 0.046}) {
                for (const double y : {-0.030, 0.030}) {
                    solid.cylinder({x, y}, 0.0, 0.0014, 0.0034, 0.0028, kFastener, 10);
                }
            }
        }
        solid.set_frame(glm::dmat4(1.0));
        std::vector<glm::dvec3> seal;
        seal.reserve(25);
        for (int i = 0; i <= 24; ++i) {
            const TubStation at = station_at(kStations, -4.0 + 1.85 * i / 24.0);
            seal.emplace_back(side * (at.sill_half_m - 0.008), at.sill_height_m + 0.006, at.z_m);
        }
        solid.rod(seal, 0.0060, kRubber, 10);
    }
    solid.set_casts_shadow(true);
    solid.box({-0.545, kFloorM, kBulkheadM}, {0.545, 0.68, kBulkheadM + 0.02}, kHull);
    const TubStation& front = kStations.front();
    solid.face({glm::dvec3(-front.wall_half_m, kFloorM, front.z_m),
                {front.wall_half_m, kFloorM, front.z_m},
                {front.sill_half_m, front.sill_height_m, front.z_m},
                {-front.sill_half_m, front.sill_height_m, front.z_m}},
               kHull);
    for (const double x : {-kPedalApartM, kPedalApartM}) { // Where the heels slide.
        solid.box({x - 0.060, kFloorM, -3.85}, {x + 0.060, kFloorM + 0.003, -3.25}, kRubber);
        for (int i = 0; i < 24; ++i) {
            const double z = -3.84 + 0.025 * i;
            solid.box({x - 0.055, kFloorM + 0.0025, z}, {x + 0.055, kFloorM + 0.0055, z + 0.010}, kRubber);
        }
    }
}

/// Handles on both sides, and the light and the canopy switch on the right.
void add_wall_fittings(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    // A bent tube under the right beam to pull oneself up by, and a short one on the left.
    solid.rod({{0.462, 0.655, -3.300},
               {0.436, 0.652, -3.285},
               {0.424, 0.650, -3.250},
               {0.424, 0.664, -3.090},
               {0.432, 0.668, -3.055},
               {0.462, 0.672, -3.040}},
              0.0085, kTube, 14);
    solid.rod({{-0.470, 0.660, -2.700},
               {-0.436, 0.655, -2.690},
               {-0.424, 0.640, -2.650},
               {-0.430, 0.600, -2.600},
               {-0.480, 0.560, -2.580}},
              0.0085, kTube, 14);
    // Map light on its arm.
    solid.rod({{0.470, 0.640, -2.780}, {0.450, 0.632, -2.800}, {0.438, 0.630, -2.830}}, 0.0060, kBlack, 10);
    solid.rod({{0.438, 0.630, -2.826}, {0.430, 0.622, -2.872}}, 0.0125, kBlack, 18);
    solid.rod({{0.430, 0.622, -2.872}, {0.4294, 0.6214, -2.875}}, 0.0100, kLightGray, 18);
    // Braces from the beam down to the consoles.
    for (const double side : {-1.0, 1.0}) {
        for (const double z : {-2.95, -2.48}) {
            const TubStation by = station_at(kStations, z);
            solid.skin(
                {ring({side * (by.sill_half_m - 0.002), by.sill_height_m - 0.096, z}, {0.020, 0.0, 0.0},
                      {0.0, 0.0, 0.024}, 8.0, 20),
                 ring({side * 0.525, 0.56, z}, {0.016, 0.0, 0.0}, {0.0, 0.0, 0.022}, 8.0, 20),
                 ring({side * 0.538, kConsoleTopM - 0.01, z}, {0.016, 0.0, 0.0}, {0.0, 0.0, 0.022}, 8.0, 20)},
                kConsole);
        }
    }
}

/// The instrument panel with its hood, and what stands out under the glass.
void add_panel(SolidBuilder& solid) {
    const glm::dmat4 main = f22_surface(Surface::kMain);
    solid.set_frame(main);
    solid.plate({mm(-316, -344), mm(316, -344), mm(316, -104), mm(262, -22), mm(244, -2), mm(-244, -2),
                 mm(-262, -22), mm(-316, -104)},
                -0.012, 0.0, kHull);
    add_glareshield(solid, {mm(-328, -300), mm(-327, -100), mm(-270, -14), mm(-248, 7), mm(248, 7),
                            mm(270, -14), mm(327, -100), mm(328, -300)});
    solid.set_frame(main);
    for (const double side : {-1.0, 1.0}) {
        for (const auto& [x, y] : {std::pair{306.0, -334.0}, std::pair{306.0, -112.0},
                                   std::pair{240.0, -96.0}, std::pair{108.0, -338.0}}) {
            add_screw_head(solid, mm(side * x, y), 0.0, 0.0042, kFastener);
        }
    }
    // The control panel stands on a block, whose top is the hood in front of the glass.
    solid.set_frame(f22_surface(Surface::kIcp));
    solid.box({mm(-118, -103), -0.045}, {mm(118, 0), -0.0005}, kBeam);
    solid.skin({ring(glm::dvec3(mm(0, 4), -0.010), {0.122, 0.0, 0.0}, {0.0, 0.006, 0.0}, 8.0, 36),
                ring(glm::dvec3(mm(0, 8), -0.110), {0.116, 0.0, 0.0}, {0.0, 0.012, 0.0}, 8.0, 36),
                ring(glm::dvec3(mm(0, -4), -0.230), {0.100, 0.0, 0.0}, {0.0, 0.020, 0.0}, 8.0, 36)},
               kGlareshield);
    // Lens of the projector, sunk into it.
    solid.set_frame(glm::dmat4(1.0));
    solid.skin({ring({0.0, 1.118, -3.545}, {0.072, 0.0, 0.0}, {0.0, 0.010, -0.050}, 3.0, 36),
                ring({0.0, 1.128, -3.545}, {0.060, 0.0, 0.0}, {0.0, 0.008, -0.040}, 3.0, 36)},
               Paint{0.010, 0.016, 0.014, 0.0, Finish::kGloss});
}

/// Thick posts at both sides of the glass that close over its top in an arch.
void add_arched_frame(SolidBuilder& solid, const HudGlass& glass) {
    const glm::dvec3 normal = glm::cross(glass.right, glass.up);
    solid.set_frame(glm::dmat4(glm::dvec4(glass.right, 0.0), glm::dvec4(glass.up, 0.0),
                               glm::dvec4(normal, 0.0), glm::dvec4(glass.center, 1.0)));
    const double x = glass.half_width_m;
    const double y = glass.half_height_m;
    // Across the post: its middle, half its width in the plane of the glass and half its depth.
    std::vector<SolidBuilder::Section> sections;
    const auto add = [&](double at_x, double at_y, double turn_deg, double half_in, double half_deep) {
        const double turn = glm::radians(turn_deg);
        sections.push_back({{at_x, at_y, -0.006 - half_deep},
                            {half_in * std::cos(turn), half_in * std::sin(turn), 0.0},
                            {0.0, 0.0, half_deep},
                            6.0});
    };
    constexpr int kSteps = 5;
    add(x + 0.006, -y - 0.012, 0.0, 0.0095, 0.027);
    add(x + 0.006, y - 0.050, 0.0, 0.0062, 0.013);
    for (int i = 0; i <= kSteps; ++i) { // Around the corner.
        const double share = static_cast<double>(i) / kSteps;
        const double angle = glm::radians(90.0 * share);
        add(x - 0.034 + 0.040 * std::cos(angle), y - 0.034 + 0.036 * std::sin(angle), 90.0 * share,
            glm::mix(0.0060, 0.0028, share), glm::mix(0.013, 0.007, share));
    }
    add(0.0, y + 0.0025, 90.0, 0.0024, 0.006);
    for (std::size_t i = sections.size() - 1; i-- > 0;) { // The other side is its mirror image.
        SolidBuilder::Section other = sections.at(i);
        other.center.x = -other.center.x;
        other.half_x.x = -other.half_x.x;
        sections.push_back(other);
    }
    solid.loft(sections, kPost, 3, 24);
    // What the posts stand on.
    solid.box({-x - 0.014, -y - 0.030, -0.100}, {x + 0.014, -y - 0.008, -0.026}, kPost);
}

/// Two low panels in front of the consoles, with a shelf behind them that runs to the instrument panel.
void add_side_panels(SolidBuilder& solid) {
    for (const double side : {-1.0, 1.0}) {
        const Surface surface = side < 0.0 ? Surface::kLeftAux : Surface::kRightAux;
        solid.set_frame(f22_surface(surface));
        std::vector<glm::dvec2> outline{mm(side * 0, -4), mm(side * 268, -4), mm(side * 266, 60),
                                        mm(side * 210, 150), mm(side * 0, 150)};
        if (side < 0.0) {
            std::ranges::reverse(outline);
        }
        solid.plate(outline, -0.012, 0.0, kConsole);
        solid.rod({glm::dvec3(mm(side * 1, 149), -0.004), glm::dvec3(mm(side * 209, 149), -0.004)}, 0.0045,
                  kConsole, 12);
        const glm::dvec3 top(f22_surface(surface) * glm::dvec4(mm(0, 150), 0.0, 1.0));
        solid.set_frame(glm::dmat4(1.0));
        const double inner = side * kConsoleInnerM;
        const double low_x = std::min(inner, side * 0.462);
        const double high_x = std::max(inner, side * 0.462);
        solid.box({low_x, top.y - 0.012, -3.50}, {high_x, top.y, top.z + 0.004}, kConsole);
        // Its inner side down to the floor, with ribs, and the wall behind the shelf.
        solid.box({std::min(inner, inner + side * 0.006), kFloorM, -3.50},
                  {std::max(inner, inner + side * 0.006), top.y, kAuxFrontM - 0.05}, kHull);
        solid.box({std::min(inner, inner + side * 0.006), kFloorM, kAuxFrontM - 0.06},
                  {std::max(inner, inner + side * 0.006), kConsoleTopM, kConsoleFrontM}, kHull);
        solid.box({std::min(inner, side * 0.445), top.y - 0.01, -3.50},
                  {std::max(inner, side * 0.445), 0.69, -3.49}, kBeam);
        for (const double z : {-3.47, -3.42, -3.37}) {
            solid.box({inner - side * 0.004 - 0.004, 0.30, z},
                      {inner - side * 0.004 + 0.004, top.y, z + 0.008}, kConsole);
        }
    }
    // Left: the frame around the slot of the gear handle, striped.
    solid.set_frame(f22_surface(Surface::kLeftAux));
    const glm::dvec2 middle = mm(-46, 62);
    const glm::dvec2 half = mm(33, 46);
    const double z = 0.0022;
    solid.box({middle - half, z}, {middle + half, z + 0.0006}, kHazardYellow);
    solid.box({middle - half + 0.0055, z + 0.0004}, {middle + half - 0.0055, z + 0.0012}, kPlateBlack);
    for (int i = 0; i < 20; ++i) { // Slanted black bars along its four sides.
        const double at = -1.0 + (i + 0.5) / 10.0;
        for (const double end : {-1.0, 1.0}) {
            const glm::dvec2 across = middle + glm::dvec2(end * (half.x - 0.00275), at * half.y);
            solid.line(across - glm::dvec2(0.0025, 0.0014), across + glm::dvec2(0.0025, 0.0014), z + 0.0009,
                       0.0020, kBlack);
            if (i % 3 != 2) {
                const glm::dvec2 along = middle + glm::dvec2(at * half.x, end * (half.y - 0.00275));
                solid.line(along - glm::dvec2(0.0014, 0.0025), along + glm::dvec2(0.0014, 0.0025), z + 0.0009,
                           0.0015, kBlack);
            }
        }
    }
    solid.box({mm(-65, 27), z + 0.001}, {mm(-51, 97), z + 0.0018}, kBlack);
    // Right: an outlet for air, and a socket under a cap on a cord.
    solid.set_frame(f22_surface(Surface::kRightAux));
    solid.box({mm(20, 42), 0.0}, {mm(80, 102), 0.0030}, kCoverPlate);
    for (const double x : {27.0, 73.0}) {
        for (const double y : {49.0, 95.0}) {
            add_screw_head(solid, mm(x, y), 0.0030, 0.0032, kMetal);
        }
    }
    const glm::dmat4 aux = solid.frame();
    solid.set_frame(aux * glm::translate(glm::dmat4(1.0), glm::dvec3(mm(50, 72), 0.003)));
    solid.turned(std::array<glm::dvec2, 6>{{{0.0200, 0.0},
                                            {0.0200, 0.0140},
                                            {0.0175, 0.0165},
                                            {0.0150, 0.0140},
                                            {0.0135, 0.0040},
                                            {0.0, 0.0040}}},
                 kKnobGray, 32);
    solid.cylinder({0.0, 0.0}, 0.0040, 0.0044, 0.0130, 0.0130, kBlack, 24);
    solid.set_frame(aux * glm::translate(glm::dmat4(1.0), glm::dvec3(mm(172, 88), 0.0)));
    solid.cylinder({0.0, 0.0}, 0.0, 0.0030, 0.0190, 0.0185, kCoverPlate, 28);
    solid.cylinder({0.0, 0.0}, 0.0030, 0.0150, 0.0135, 0.0130, kKnobGray, 24);
    solid.rod({{0.0, -0.012, 0.012},
               {0.004, -0.030, 0.010},
               {0.000, -0.046, 0.006},
               {-0.010, -0.040, 0.003},
               {-0.016, -0.016, 0.002}},
              0.0011, Paint{0.20, 0.12, 0.05, 0.0, Finish::kCloth}, 6);
}

/// The display between the knees stands on a foot.
void add_center(SolidBuilder& solid) {
    solid.set_frame(f22_surface(Surface::kPedestal));
    solid.box({-0.100, -0.418, -0.050}, {0.100, -0.212, -0.0005}, kConsole);
    solid.set_frame(glm::dmat4(1.0));
    solid.skin({ring({0.0, 0.67, -3.33}, {0.086, 0.0, 0.0}, {0.0, 0.0, 0.045}, 8.0),
                ring({0.0, kFloorM, -3.36}, {0.094, 0.0, 0.0}, {0.0, 0.0, 0.060}, 8.0)},
               kHull);
    solid.box({-0.070, 0.42, -3.56}, {0.070, 0.80, -3.44}, kBlack);
    for (const double side : {-1.0, 1.0}) { // Wires down its sides.
        solid.rod({{side * 0.108, 0.79, -3.46},
                   {side * 0.104, 0.68, -3.42},
                   {side * 0.106, 0.50, -3.37},
                   {side * 0.116, 0.32, -3.36},
                   {side * 0.170, kFloorM + 0.006, -3.40}},
                  0.0042, kRubber, 8);
    }
}

void add_consoles(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    for (const double side : {-1.0, 1.0}) {
        const double inner = side * kConsoleInnerM;
        const double outer = side * 0.548;
        solid.box({std::min(inner, outer), kFloorM, kConsoleFrontM - 0.04},
                  {std::max(inner, outer), kConsoleTopM, kConsoleRearM}, kConsole);
        solid.box({std::min(inner, outer), kFloorM, kConsoleRearM},
                  {std::max(inner, outer), kConsoleTopM + 0.04, kBulkheadM}, kHull);
        solid.rod(
            {{inner, kConsoleTopM - 0.005, kConsoleFrontM}, {inner, kConsoleTopM - 0.005, kConsoleRearM}},
            0.0065, kConsole, 12);
        for (int i = 0; i < 12; ++i) {
            const double z = kConsoleFrontM + 0.03 + 0.07 * i;
            solid.rod({{inner, 0.450, z}, {inner - side * 0.0016, 0.450, z}}, 0.0034, kFastener, 8);
        }
    }
    // Left: the housing of the throttles, with a slot for each.
    solid.set_frame(f22_surface(Surface::kLeftConsole));
    const double x = kThrottleMm;
    solid.box({mm(x - 57, -368), 0.0}, {mm(x + 57, -82), 0.0060}, kCoverPlate);
    solid.skin({ring({x * 0.001, -0.225, 0.0055}, {0.0530, 0.0, 0.0}, {0.0, 0.139, 0.0}, 12.0, 40),
                ring({x * 0.001, -0.225, 0.0085}, {0.0505, 0.0, 0.0}, {0.0, 0.1365, 0.0}, 12.0, 40)},
               kPlateBlack);
    for (const double lever : {x - 23.0, x + 23.0}) {
        solid.box({mm(lever - 8.5, -352), 0.0083}, {mm(lever + 8.5, -98), 0.0089}, kBlack);
        for (const double edge : {-6.2, 6.2}) { // Brushes that keep dust out.
            solid.box({mm(lever + edge - 2.2, -350), 0.0086}, {mm(lever + edge + 2.2, -100), 0.0102},
                      kRubber);
        }
    }
    for (const auto& [y, word] : {std::pair{-118.0, "MAX"}, std::pair{-192.0, "MIL"},
                                  std::pair{-302.0, "IDLE"}, std::pair{-346.0, "OFF"}}) {
        solid.text(mm(x, y), 0.0087, 0.0036, word, kLettering);
    }
    for (const double corner_x : {x - 52.0, x + 52.0}) {
        for (const double y : {-361.0, -225.0, -89.0}) {
            add_screw_head(solid, mm(corner_x, y), 0.0060, 0.0030, kFastener);
        }
    }
    add_cover(solid, mm(-204, -388), mm(70, 92), 0.0002, kCoverPlate, 3, 3);
    add_cover(solid, mm(-69, -640), mm(58, 52), 0.0002, kCoverPlate, 2, 2);
    add_cover(solid, mm(-204, -588), mm(70, 104), 0.0002, kCoverPlate, 3, 3);
    add_cover(solid, mm(-140, -770), mm(128, 70), 0.0002, kCoverPlate, 4, 3);
    // Right: the block that the stick stands on, its armrest and covers.
    solid.set_frame(f22_surface(Surface::kRightConsole));
    std::vector<glm::dvec2> block{mm(14, -236), mm(130, -236), mm(130, -90), mm(98, -46), mm(14, -46)};
    solid.plate(block, 0.0, 0.0060, kCoverPlate);
    for (const glm::dvec2& at : {mm(23, -227), mm(121, -227), mm(121, -94), mm(94, -55), mm(23, -55)}) {
        add_screw_head(solid, at, 0.0060, 0.0036, kFastener);
    }
    solid.skin({ring({0.072, -0.140, 0.0055}, {0.044, 0.0, 0.0}, {0.0, 0.074, 0.0}, 6.0, 32),
                ring({0.072, -0.140, 0.0340}, {0.040, 0.0, 0.0}, {0.0, 0.066, 0.0}, 6.0, 32),
                ring({0.072, -0.140, 0.0420}, {0.033, 0.0, 0.0}, {0.0, 0.054, 0.0}, 5.0, 32)},
               kPlateBlack);
    add_folded_armrest(solid, mm(72, -262), kSeatGray, kCushion);
    add_cover(solid, mm(72, -490), mm(58, 42), 0.0002, kCoverPlate, 2, 2);
    add_cover(solid, mm(72, -620), mm(58, 80), 0.0002, kCoverPlate, 2, 3);
    add_cover(solid, mm(208, -570), mm(70, 76), 0.0002, kCoverPlate, 3, 3);
    add_cover(solid, mm(140, -776), mm(126, 64), 0.0002, kCoverPlate, 4, 2);
}

/// The sockets of the gear's lights with their words: nose, left and right.
struct GearLight {
    glm::dvec2 at_mm;
    std::string_view word;
};
constexpr std::array<GearLight, 3> kGearLights{
    {{{-46.0, 134.0}, "NOSE"}, {{-60.0, 119.0}, "LEFT"}, {{-32.0, 119.0}, "RIGHT"}}};

void add_gear_lights(SolidBuilder& solid, bool lit) {
    solid.set_frame(f22_surface(Surface::kLeftAux));
    for (const GearLight& light : kGearLights) {
        const glm::dvec2 middle = light.at_mm * 0.001;
        const glm::dvec2 half = mm(12.5, 6.0);
        if (lit) {
            solid.box({middle - half + 0.0016, 0.0050}, {middle + half - 0.0016, 0.0056},
                      paint_from(0x28D848, kLampGlow));
            solid.text(middle, 0.0058, 0.0034, light.word, kBlack);
        } else {
            solid.box({middle - half, 0.0}, {middle + half, 0.0048}, kBlack);
            solid.text(middle, 0.0050, 0.0034, light.word, dimmed(kLettering, 0.45));
        }
    }
}

/// From where the stick of the F-16C stands to the block on this console.
glm::dmat4 stick_shift() {
    return glm::translate(glm::dmat4(1.0),
                          glm::dvec3(kConsoleInnerM + 0.072, kConsoleTopM + 0.043, kConsoleFrontM + 0.140) -
                              kStickPivotM);
}

} // namespace

glm::dmat4 f22_surface(Surface surface) {
    // Estimated from pictures.
    switch (surface) {
    case Surface::kIcp:
        return glm::translate(body_from_surface(Surface::kMain), glm::dvec3(0.0, 0.006, 0.038));
    case Surface::kLeftAux:
        return turned_to({-kConsoleInnerM, kConsoleTopM, kAuxFrontM}, 33.0);
    case Surface::kRightAux:
        return turned_to({kConsoleInnerM, kConsoleTopM, kAuxFrontM}, 33.0);
    default:
        return body_from_surface(surface);
    }
}

void add_f22_structure(SolidBuilder& solid, const HudGlass& glass) {
    add_walls(solid);
    add_wall_fittings(solid);
    add_panel(solid);
    add_deck(solid, kDeck);
    add_arched_frame(solid, glass);
    add_side_panels(solid);
    add_center(solid);
    add_consoles(solid);
    add_gear_lights(solid, false);
    add_seat(solid);
    add_pedal_rails(solid);
}

glm::dmat4 f22_gear_hinge() {
    return glm::translate(f22_surface(Surface::kLeftAux), glm::dvec3(mm(-58, 62), -0.012));
}

core::MeshData f22_part(CockpitPart part) {
    SolidBuilder solid;
    switch (part) {
    case CockpitPart::kThrottle:
        solid.set_frame(f22_surface(Surface::kLeftConsole) *
                        glm::translate(glm::dmat4(1.0), glm::dvec3(mm(kThrottleMm, -225), 0.0085)) *
                        glm::rotate(glm::dmat4(1.0), glm::radians(90.0), glm::dvec3(1.0, 0.0, 0.0)));
        add_slab_throttles(solid, 0.046);
        return solid.take();
    case CockpitPart::kStick:
        return moved(cockpit_part(part), stick_shift());
    case CockpitPart::kGearHandle:
    case CockpitPart::kGearHandleLight:
        return moved(cockpit_part(part), f22_gear_hinge() * glm::inverse(f16c_gear_hinge()));
    case CockpitPart::kGearLights:
        add_gear_lights(solid, true);
        return solid.take();
    default:
        return cockpit_part(part);
    }
}

PartPose f22_part_pose(CockpitPart part, const CockpitReadings& readings, double local_time_h) {
    const PartPose found = cockpit_part_pose(part, readings, local_time_h);
    switch (part) {
    case CockpitPart::kGearHandle:
    case CockpitPart::kGearHandleLight:
        return moved(found, f22_gear_hinge() * glm::inverse(f16c_gear_hinge()));
    case CockpitPart::kStick:
        return moved(found, stick_shift());
    default:
        return found;
    }
}

} // namespace circuit::game

#include "game/cockpit_f18c_shapes.h"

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
constexpr double kBulkheadM = -2.15;
constexpr double kBowM = -3.43; ///< Of the canopy, as in tools/make_f18c.py.
constexpr double kThrottleMm = -66.0;

constexpr Paint kHornetGray{0.150, 0.172, 0.200, 0.0}; ///< Blue-grey of the frames and consoles.
constexpr Paint kFrame{0.040, 0.043, 0.047, 0.0};      ///< Of the canopy.
constexpr Paint kWall{0.046, 0.049, 0.053, 0.0};
constexpr Paint kQuilt{0.060, 0.072, 0.066, 0.0, Finish::kCloth};
constexpr Paint kFloor{0.050, 0.055, 0.062, 0.0};
constexpr Paint kBlock{0.27, 0.28, 0.285, 0.0};
constexpr Paint kGreenWool{0.058, 0.072, 0.034, 0.0, Finish::kFleece};
constexpr Paint kGreenCloth{0.045, 0.060, 0.042, 0.0, Finish::kCloth};
constexpr Paint kBucket{0.052, 0.054, 0.057, 0.0};
constexpr Paint kLoopYellow{0.66, 0.42, 0.02, 0.0, Finish::kPolymer};
constexpr Paint kHazardYellow{0.66, 0.47, 0.02, 0.0, Finish::kFlat};

/// The edge of the opening in f18c_lod0.glb; the walls are inside its skin.
constexpr std::array<TubStation, 11> kStations = {{
    {-4.10, 0.444, 0.657, 0.490},
    {-3.98, 0.454, 0.649, 0.500},
    {-3.75, 0.472, 0.630, 0.530},
    {-3.50, 0.483, 0.618, 0.545},
    {-3.25, 0.489, 0.613, 0.546},
    {-2.85, 0.490, 0.617, 0.548},
    {-2.55, 0.475, 0.644, 0.549},
    {-2.20, 0.448, 0.672, 0.549},
    {-2.00, 0.400, 0.726, 0.500},
    {-1.75, 0.340, 0.837, 0.440},
    {-1.56, 0.080, 1.000, 0.300},
}};
/// Above the edge of the opening, as far as the foot of the windshield.
constexpr std::array<DeckStation, 6> kDeck{{{-3.43, 0.478, 0.640, 0.800},
                                            {-3.75, 0.470, 0.650, 0.800},
                                            {-4.10, 0.444, 0.676, 0.800},
                                            {-4.42, 0.416, 0.697, 0.795},
                                            {-4.75, 0.332, 0.736, 0.786},
                                            {-4.95, 0.200, 0.764, 0.780}}};

/// Blue-grey sills over dark walls, and the lower frame of the canopy that stands on them.
void add_walls(SolidBuilder& solid) {
    solid.set_casts_shadow(false);
    const auto profile = [](double side, const TubStation& at) {
        const double in = std::min(1.0, at.sill_half_m / 0.30);
        const double low = at.z_m > kBulkheadM - 0.01 ? at.sill_height_m - 0.10 : kFloorM;
        const double s = at.sill_half_m;
        const double h = at.sill_height_m;
        const auto point = [&](double x, double y) { return glm::dvec3(side * x, y, at.z_m); };
        return std::array<glm::dvec3, 7>{point(s - 0.003, h + 0.004),
                                         point(s - 0.030 * in, h + 0.002),
                                         point(s - 0.036 * in, h - 0.006),
                                         point(s - 0.032 * in, h - 0.060),
                                         point(s - 0.004 * in, h - 0.068),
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
                           j < 4 ? kHornetGray : (j == 5 ? kFloor : kWall), false);
            }
        }
        // The frame of the canopy from the bow to the rear: a black beam with holes, and bolts below them.
        constexpr int kPieces = 18;
        std::vector<std::vector<glm::dvec3>> rings;
        rings.reserve(kPieces + 1);
        for (int i = 0; i <= kPieces; ++i) {
            const double z = std::lerp(kBowM + 0.02, -2.02, static_cast<double>(i) / kPieces);
            const TubStation at = station_at(kStations, z);
            rings.push_back(ring({side * (at.sill_half_m - 0.014), at.sill_height_m + 0.050, z},
                                 {0.011, 0.0, 0.0}, {-side * 0.004, 0.041, 0.0}, 7.0, 24));
        }
        solid.skin(rings, kFrame);
        for (int i = 0; i < 13; ++i) {
            const double z = -3.34 + 0.105 * i;
            const TubStation at = station_at(kStations, z);
            const TubStation next = station_at(kStations, z + 0.05);
            const glm::dvec3 along(side * (next.sill_half_m - at.sill_half_m),
                                   next.sill_height_m - at.sill_height_m, 0.05);
            const glm::dvec3 out = glm::normalize(glm::cross(along, glm::dvec3(0.0, side, 0.0)));
            solid.set_frame(lying({side * (at.sill_half_m - 0.0262), at.sill_height_m + 0.060, z},
                                  out + glm::dvec3(0.0, -0.09, 0.0), along * side));
            solid.turned(
                std::array<glm::dvec2, 4>{{{0.0195, 0.0}, {0.0190, 0.0016}, {0.0168, 0.0016}, {0.0160, 0.0}}},
                kFrame, 20);
            solid.cylinder({0.0, 0.0}, 0.0, 0.0007, 0.0162, 0.0162, kBlack, 20);
            for (const double x : {-0.040, 0.0}) {
                solid.cylinder({x, -0.029}, 0.0, 0.0018, 0.0038, 0.0030, kMetal, 8);
            }
        }
        solid.set_frame(glm::dmat4(1.0));
        // Quilted padding under the sill beside the knees.
        for (int i = 0; i < 6; ++i) {
            const double z = -3.27 + 0.062 * i;
            const TubStation at = station_at(kStations, z);
            solid.loft(
                {{{side * (at.wall_half_m - 0.012), 0.548, z}, {0.0, 0.0, 0.029}, {0.010, 0.0, 0.0}, 3.0},
                 {{side * (at.wall_half_m - 0.022), 0.530, z}, {0.0, 0.0, 0.031}, {0.014, 0.0, 0.0}, 3.0},
                 {{side * (at.wall_half_m - 0.016), 0.500, z}, {0.0, 0.0, 0.029}, {0.010, 0.0, 0.0}, 3.0}},
                kQuilt, 2, 16);
        }
        for (const double z : {-3.02, -2.74, -2.46}) { // Ribs.
            const TubStation at = station_at(kStations, z);
            solid.loft({{{side * (at.wall_half_m - 0.004), kConsoleTopM, z},
                         {0.0, 0.0, 0.012},
                         {0.010, 0.0, 0.0},
                         6.0},
                        {{side * (at.sill_half_m - 0.002), at.sill_height_m - 0.064, z},
                         {0.0, 0.0, 0.012},
                         {0.014, 0.0, 0.0},
                         6.0}},
                       kWall, 2, 16);
        }
    }
    solid.set_casts_shadow(true);
    solid.box({-0.545, kFloorM, kBulkheadM}, {0.545, 0.68, kBulkheadM + 0.02}, kWall);
    const TubStation& front = kStations.front();
    solid.face({glm::dvec3(-front.wall_half_m, kFloorM, front.z_m),
                {front.wall_half_m, kFloorM, front.z_m},
                {front.sill_half_m, front.sill_height_m, front.z_m},
                {-front.sill_half_m, front.sill_height_m, front.z_m}},
               kWall);
    for (const double x : {-kPedalApartM, kPedalApartM}) { // Where the heels slide.
        solid.box({x - 0.060, kFloorM, -3.85}, {x + 0.060, kFloorM + 0.004, -3.25}, kRubber);
        for (int i = 0; i < 24; ++i) {
            const double z = -3.84 + 0.025 * i;
            solid.box({x - 0.055, kFloorM + 0.0035, z}, {x + 0.055, kFloorM + 0.0065, z + 0.010}, kRubber);
        }
    }
}

/// The bow between windshield and canopy with its bolts, two mirrors, the compass, and two warning lights.
void add_bow(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    const auto on_bow = [](double angle, double in_m) {
        const double c = std::cos(angle);
        return glm::dvec3(-(0.494 - in_m) * std::copysign(std::pow(std::abs(c), 0.92), c),
                          0.628 + (0.760 - in_m) * std::pow(std::max(std::sin(angle), 0.0), 0.85), kBowM);
    };
    constexpr int kPieces = 40;
    std::vector<std::vector<glm::dvec3>> rings;
    rings.reserve(kPieces + 1);
    for (int i = 0; i <= kPieces; ++i) {
        const double angle = std::numbers::pi * i / kPieces;
        const glm::dvec3 middle = on_bow(angle, 0.010);
        const glm::dvec3 out = glm::normalize(middle - on_bow(angle, 0.05));
        rings.push_back(ring(middle, {0.0, 0.0, -0.030}, out * 0.0225, 6.0, 24));
    }
    solid.skin(rings, kFrame);
    for (int i = 2; i < 2 * kPieces - 1; ++i) {
        const double angle = std::numbers::pi * i / (2.0 * kPieces);
        const glm::dvec3 in = glm::normalize(on_bow(angle, 0.05) - on_bow(angle, 0.0));
        const glm::dvec3 at = on_bow(angle, 0.0325) + glm::dvec3(0.0, 0.0, i % 2 == 0 ? 0.017 : -0.017);
        solid.rod({at - in * 0.001, at + in * 0.0016}, 0.0036, kFastener, 8);
    }
    for (const double side : {-1.0, 1.0}) {
        const double angle = side < 0.0 ? 0.74 : std::numbers::pi - 0.74;
        const glm::dvec3 foot = on_bow(angle, 0.030);
        const glm::dvec3 middle = foot + glm::dvec3(-side * 0.030, -0.045, 0.040);
        solid.set_frame(glm::dmat4(1.0));
        solid.rod({foot, middle}, 0.0055, kFrame, 10);
        solid.set_frame(lying(middle, glm::normalize(kPilotEyeBodyM - middle + glm::dvec3(0.0, 0.10, 0.10)),
                              {1.0, 0.0, -side * 0.3}));
        solid.skin({ring({0.0, 0.0, -0.012}, {0.024, 0.0, 0.0}, {0.0, 0.058, 0.0}, 3.0, 36),
                    ring({0.0, 0.0, 0.000}, {0.029, 0.0, 0.0}, {0.0, 0.064, 0.0}, 3.0, 36),
                    ring({0.0, 0.0, 0.004}, {0.028, 0.0, 0.0}, {0.0, 0.063, 0.0}, 3.0, 36)},
                   kFrame);
        solid.skin({ring({0.0, 0.0, 0.0038}, {0.0262, 0.0, 0.0}, {0.0, 0.0612, 0.0}, 3.0, 36),
                    ring({0.0, 0.0, 0.0044}, {0.0262, 0.0, 0.0}, {0.0, 0.0612, 0.0}, 3.0, 36)},
                   Paint{0.14, 0.17, 0.21, 0.0, Finish::kMetal});
    }
    // Lock and shoot, on the right of the bow.
    const double angle = std::numbers::pi * 0.5 + 0.42;
    const glm::dvec3 lights = on_bow(angle, 0.055) + glm::dvec3(0.0, 0.0, 0.020);
    solid.set_frame(lying(lights, kPilotEyeBodyM - lights, {1.0, -0.30, 0.0}));
    solid.box({-0.016, -0.026, -0.014}, {0.016, 0.026, 0.004}, kBlock);
    for (const auto& [y, word] : {std::pair{0.015, "LOCK"}, std::pair{0.0, "SHOOT"}, std::pair{-0.015, ""}}) {
        solid.box({-0.012, y - 0.0055, 0.0035}, {0.012, y + 0.0055, 0.0050}, kBlack);
        solid.text({0.0, y}, 0.0052, 0.0036, word, dimmed(kLettering, 0.35));
    }
}

/// The compass on its arm at the right of the hood. Its card is a part of its own in the F-16C; here it is
/// drawn without numbers.
void add_side_fittings(SolidBuilder& solid) {
    // Canopy jettison: a flat striped handle that hangs from the left sill beside the panel.
    solid.set_frame(glm::dmat4(1.0));
    const glm::dvec3 low(-0.438, 0.612, -3.235);
    const glm::dvec3 high(-0.428, 0.842, -3.395);
    const glm::dvec3 up = glm::normalize(high - low);
    const glm::dvec3 wide = glm::normalize(glm::cross(up, glm::dvec3(-0.35, 0.0, -1.0))) * 0.0125;
    const glm::dvec3 deep = glm::normalize(glm::cross(up, wide)) * 0.0060;
    constexpr int kStripes = 18;
    for (int i = 0; i < kStripes; ++i) {
        const glm::dvec3 from = glm::mix(low, high, static_cast<double>(i) / kStripes);
        const glm::dvec3 to = glm::mix(low, high, static_cast<double>(i + 1) / kStripes);
        const glm::dvec3 slant = up * 0.0065;
        const auto slanted = [&](const glm::dvec3& at) {
            std::vector<glm::dvec3> points = ring(at, wide, deep, 6.0, 20);
            for (glm::dvec3& point : points) {
                point += slant * (glm::dot(point - at, wide) / glm::dot(wide, wide));
            }
            return points;
        };
        solid.skin({slanted(from), slanted(to)}, i % 2 == 0 ? kLoopYellow : kBlack);
    }
    solid.rod({low - glm::dvec3(0.030, 0.0, 0.0), low + glm::dvec3(0.014, 0.0, 0.0)}, 0.0190, kLoopYellow,
              24);
    solid.rod({low + glm::dvec3(0.014, 0.0, 0.0), low + glm::dvec3(0.017, 0.0, 0.0)}, 0.0060, kMetal, 12);
    // Dispenser: a red mushroom on the left sill.
    solid.set_frame(lying({-0.455, 0.588, -2.960}, {1.0, 0.25, 0.10}, {0.0, 0.0, -1.0}));
    solid.turned(std::array<glm::dvec2, 6>{{{0.0110, 0.0},
                                            {0.0110, 0.0100},
                                            {0.0220, 0.0120},
                                            {0.0225, 0.0190},
                                            {0.0190, 0.0220},
                                            {0.0, 0.0230}}},
                 kCoverRed, 32);
    solid.text({0.0, 0.0}, 0.0232, 0.0085, "DISP", kLettering);
    // Words on the walls: ground power on the left, the canopy on the right.
    solid.set_frame(lying({-0.5345, 0.512, -3.030}, {1.0, 0.0, 0.0}, {0.0, 0.0, -1.0}));
    solid.box({-0.085, -0.028, 0.0}, {0.085, 0.030, 0.0012}, kBlack);
    solid.text({0.0, 0.0225}, 0.0014, 0.0050, "GROUND POWER", kLettering);
    // What each switch turns on, too small to read from the seat: a rule for each line.
    for (const double x : {-0.042, 0.042}) {
        for (int i = 0; i < 5; ++i) {
            const double y = 0.0130 - 0.0068 * i;
            solid.line({x - 0.033, y}, {x + 0.028, y}, 0.0014, 0.0010, dimmed(kLettering, 0.5));
        }
    }
    solid.set_frame(lying({0.5345, 0.512, -3.000}, {-1.0, 0.0, 0.0}, {0.0, 0.0, 1.0}));
    solid.box({-0.026, -0.028, 0.0}, {0.026, 0.030, 0.0012}, kBlack);
    for (const auto& [y, word] : {std::pair{0.021, "OPEN"}, std::pair{0.009, "HOLD"},
                                  std::pair{-0.003, "CLOSE"}, std::pair{-0.018, "CANOPY"}}) {
        solid.text({0.0, y}, 0.0014, y < -0.01 ? 0.0066 : 0.0050, word, kLettering);
    }
    // Circuit breakers on the right wall, and the utility light with its coiled cord.
    solid.set_frame(lying({0.5345, 0.520, -2.720}, {-1.0, 0.0, 0.0}, {0.0, 0.0, 1.0}));
    solid.box({-0.075, -0.018, 0.0}, {0.075, 0.018, 0.0100}, kPlateBlack);
    constexpr std::array<std::string_view, 4> kBreakers{"FCS 3", "FCS 4", "HOOK", "LG"};
    for (std::size_t i = 0; i < kBreakers.size(); ++i) {
        const double x = -0.054 + 0.036 * static_cast<double>(i);
        solid.cylinder({x, -0.004}, 0.0100, 0.0130, 0.0072, 0.0070, kMetal, 6);
        solid.cylinder({x, -0.004}, 0.0130, 0.0190, 0.0050, 0.0046, kBlack, 16);
        solid.text({x, 0.0095}, 0.0102, 0.0034, kBreakers.at(i), kLettering);
    }
    solid.set_frame(glm::dmat4(1.0));
    solid.rod({{0.492, kConsoleTopM, -2.930}, {0.492, 0.520, -2.930}}, 0.0070, kBlack, 10);
    solid.rod({{0.492, 0.512, -2.965}, {0.492, 0.524, -2.900}}, 0.0190, kDarkGray, 24);
    solid.rod({{0.492, 0.5105, -2.968}, {0.492, 0.5110, -2.965}}, 0.0150, kLightGray, 20);
    std::vector<glm::dvec3> cord;
    constexpr int kTurns = 16;
    cord.reserve(kTurns * 8 + 1);
    for (int i = 0; i <= kTurns * 8; ++i) {
        const double share = static_cast<double>(i) / (kTurns * 8);
        const double angle = 2.0 * std::numbers::pi * i / 8.0;
        cord.emplace_back(0.486 - 0.030 * std::sin(share * std::numbers::pi) + 0.0062 * std::cos(angle),
                          kConsoleTopM + 0.009 + 0.032 * (1.0 - share) * (1.0 - share) +
                              0.0062 * std::sin(angle),
                          -2.890 + 0.200 * share);
    }
    solid.rod(cord, 0.0017, kRubber, 6);
}

/// The instrument panel under its round hood.
void add_panel(SolidBuilder& solid) {
    const glm::dmat4 main = f18_surface(Surface::kMain);
    solid.set_frame(main);
    solid.plate({mm(-318, -352), mm(-84, -352), mm(-84, -200), mm(84, -200), mm(84, -352), mm(318, -352),
                 mm(318, -132), mm(294, -82), mm(254, -42), mm(198, -14), mm(130, -2), mm(-130, -2),
                 mm(-198, -14), mm(-254, -42), mm(-294, -82), mm(-318, -132)},
                -0.012, 0.0, kHornetGray);
    const std::array<glm::dvec2, 15> hood{mm(-329, -345), mm(-331, -240), mm(-330, -180), mm(-322, -124),
                                          mm(-299, -74),  mm(-258, -33),  mm(-200, -4),   mm(-130, 10),
                                          mm(130, 10),    mm(200, -4),    mm(258, -33),   mm(299, -74),
                                          mm(322, -124),  mm(330, -180),  mm(331, -240)};
    std::vector<glm::dvec2> outline(hood.begin(), hood.end());
    outline.push_back(mm(329, -345));
    add_smooth_hood(solid, main, outline, mm(0, -170), kGlareshield,
                    std::array<HoodArch, 5>{{{-3.62, 0.415, 0.700, 1.062, 2.7},
                                             {-3.84, 0.360, 0.715, 0.975, 2.5},
                                             {-4.08, 0.285, 0.725, 0.895, 2.3},
                                             {-4.32, 0.180, 0.735, 0.828, 2.1},
                                             {-4.50, 0.040, 0.745, 0.775, 2.0}}});
    // Black surrounds of the lights over the displays.
    solid.set_frame(main);
    for (const double side : {-1.0, 1.0}) {
        std::vector<glm::dvec2> plate{mm(side * 96, -70),  mm(side * 274, -70), mm(side * 250, -48),
                                      mm(side * 196, -20), mm(side * 130, -8),  mm(side * 96, -8)};
        if (side < 0.0) {
            std::ranges::reverse(plate);
        }
        solid.plate(plate, 0.0, 0.0022, kPlateBlack);
        for (const auto& [x, y] : {std::pair{255.0, -62.0}, std::pair{104.0, -14.0}}) {
            add_screw_head(solid, mm(side * x, y), 0.0022, 0.0034, kFastener);
        }
        // Holes and bolts of the frame below.
        for (const auto& [x, y] :
             {std::pair{310.0, -270.0}, std::pair{310.0, -340.0}, std::pair{92.0, -210.0}}) {
            add_screw_head(solid, mm(side * x, y), 0.0, 0.0040, kFastener);
        }
    }
    // Round instruments, each in a square case.
    for (const RoundInstrument& instrument : kF18Standby) {
        const glm::dvec2 at = instrument.middle_mm * 0.001;
        const double r = instrument.radius_mm * 0.001;
        solid.box({at - r - 0.0015, 0.0}, {at + r + 0.0015, 0.0022}, kPlateBlack);
        const glm::dmat4 before = solid.frame();
        solid.set_frame(before * glm::translate(glm::dmat4(1.0), glm::dvec3(at, 0.0022)));
        solid.turned(std::array<glm::dvec2, 5>{{{r + 0.0008, 0.0},
                                                {r + 0.0004, 0.0042},
                                                {r - 0.0012, 0.0050},
                                                {r - 0.0026, 0.0040},
                                                {r - 0.0030, 0.0}}},
                     kDarkGray, 40);
        solid.set_frame(before);
        for (const double x : {-1.0, 1.0}) {
            for (const double y : {-1.0, 1.0}) {
                add_screw_head(solid, at + glm::dvec2(x, y) * (r - 0.0022), 0.0022, 0.0024, kMetal);
            }
        }
    }
    // The yellow ring around the button for emergency jettison.
    solid.set_frame(main * glm::translate(glm::dmat4(1.0), glm::dvec3(mm(-290, -238), 0.0)));
    solid.turned(
        std::array<glm::dvec2, 5>{
            {{0.0215, 0.0}, {0.0215, 0.0130}, {0.0190, 0.0150}, {0.0165, 0.0140}, {0.0160, 0.0020}}},
        kLoopYellow, 36);
    // The up-front control stands out from the panel, and over it the housing of the head-up display.
    const glm::dmat4 front = f18_surface(Surface::kIcp);
    solid.set_frame(front);
    solid.box({mm(-87, -134), -0.066}, {mm(87, -6), -0.0005}, kPlateBlack);
    solid.box({mm(-93, 0), -0.120}, {mm(93, 15), 0.004}, kBlock);
    solid.box({mm(-93, 4), -0.300}, {mm(93, 12), -0.118}, kGlareshield);
    solid.box({mm(26, 2), 0.0038}, {mm(50, 13), 0.0058}, kBlock);
    solid.cylinder(mm(62, 8), 0.0038, 0.0068, 0.0052, 0.0046, paint_from(0x1E8040), 20);
    solid.cylinder(mm(72, 8), 0.0038, 0.0068, 0.0046, 0.0042, kWhite, 20);
    solid.cylinder(mm(83, 8), 0.0038, 0.0110, 0.0060, 0.0052, kDarkGray, 20);
    for (const auto& [x, y] : {std::pair{-87.0, 8.0}, std::pair{0.0, 8.0}}) {
        add_screw_head(solid, mm(x, y), 0.0040, 0.0030, kFastener);
    }
    // Lights for the angle of attack at the left of the glass: they are dark here.
    solid.box({mm(-118, 22), 0.0}, {mm(-98, 80), 0.030}, kPlateBlack);
    for (const double y : {64.0, 51.0, 38.0}) {
        solid.cylinder(mm(-108, y), 0.030, 0.0306, 0.0052, 0.0052, kBlack, 20);
    }
}

/// The compass stands at the right edge of the hood.
void add_compass(SolidBuilder& solid) {
    const glm::dvec3 middle(0.398, 0.905, -3.400);
    solid.set_frame(glm::dmat4(1.0));
    solid.rod({{0.335, 0.900, -3.470}, {0.370, 0.905, -3.430}, middle}, 0.0110, kFrame, 12);
    solid.set_frame(lying(middle, kPilotEyeBodyM - middle, {1.0, 0.0, 0.5}));
    solid.skin({ring({0.0, 0.0, -0.040}, {0.026, 0.0, 0.0}, {0.0, 0.026, 0.0}, 3.0, 32),
                ring({0.0, 0.0, -0.010}, {0.037, 0.0, 0.0}, {0.0, 0.037, 0.0}, 5.0, 32),
                ring({0.0, 0.0, 0.006}, {0.037, 0.0, 0.0}, {0.0, 0.037, 0.0}, 5.0, 32)},
               kFrame);
    solid.turned(
        std::array<glm::dvec2, 4>{{{0.0300, 0.006}, {0.0290, 0.0090}, {0.0262, 0.0090}, {0.0255, 0.0060}}},
        kDarkGray, 36);
    solid.cylinder({0.0, 0.0}, 0.0060, 0.0064, 0.0258, 0.0258, kBlack, 32);
    solid.box({-0.0190, -0.0085, 0.0062}, {0.0190, 0.0085, 0.0068}, Paint{0.10, 0.10, 0.095, 0.0});
    for (int i = -4; i <= 4; ++i) {
        solid.line({0.0042 * i, -0.0075}, {0.0042 * i, i % 2 == 0 ? -0.0010 : -0.0040}, 0.0070, 0.0006,
                   kLettering);
    }
    solid.line({0.0, -0.011}, {0.0, 0.011}, 0.0072, 0.0007, kLettering);
    for (const double x : {-0.0300, 0.0300}) {
        for (const double y : {-0.0300, 0.0300}) {
            add_screw_head(solid, {x, y}, 0.0060, 0.0030, kMetal);
        }
    }
}

/// An outlet for air between the instrument panel and the panel at the knee: a wedge with slats.
void add_louver(SolidBuilder& solid, double side) {
    solid.skin({ring({side * 0.036, 0.192, 0.006}, {0.026, 0.0, 0.0}, {0.0, 0.0, 0.006}, 8.0, 20),
                ring({side * 0.036, 0.320, 0.022}, {0.022, 0.0, 0.0}, {0.0, 0.0, 0.022}, 8.0, 20)},
               kHornetGray);
    const auto front = [](double y) { return 0.0125 + (y - 0.192) * (0.0315 / 0.128); };
    for (int i = 0; i < 3; ++i) {
        const double x = side * (0.022 + 0.014 * i);
        solid.skin({ring({x, 0.202, front(0.202)}, {0.0045, 0.0, 0.0}, {0.0, 0.0, 0.0008}, 8.0, 12),
                    ring({x, 0.310, front(0.310)}, {0.0040, 0.0, 0.0}, {0.0, 0.0, 0.0008}, 8.0, 12)},
                   kBlack);
        solid.rod({{x + side * 0.006, 0.202, front(0.202) + 0.002},
                   {x + side * 0.006, 0.310, front(0.310) + 0.002}},
                  0.0020, kHornetGray, 8);
    }
}

/// The panels at the knees, painted like the frames, with black plates on them.
void add_side_panels(SolidBuilder& solid) {
    for (const double side : {-1.0, 1.0}) {
        const glm::dmat4 frame = f18_surface(side < 0.0 ? Surface::kLeftAux : Surface::kRightAux);
        solid.set_frame(frame);
        std::vector<glm::dvec2> outline{
            mm(0, 0),  mm(side * 264, 0), mm(side * 252, 90), mm(side * 206, 200), mm(side * 188, 330),
            mm(0, 330)};
        if (side < 0.0) {
            std::ranges::reverse(outline);
        }
        solid.plate(outline, -0.012, 0.0, kHornetGray);
        solid.rod({glm::dvec3(side * 0.001, 0.0, -0.003), {side * 0.001, 0.330, -0.003}}, 0.0055, kHornetGray,
                  12);
        add_louver(solid, side);
        for (const double y : {14.0, 190.0}) {
            add_screw_head(solid, mm(side * 8, y), 0.0, 0.0036, kFastener);
        }
        solid.set_frame(glm::dmat4(1.0));
        const glm::dvec3 top(frame * glm::dvec4(0.0, 0.330, 0.0, 1.0));
        const double inner = side * kConsoleInnerM;
        solid.face({glm::dvec3(inner, kFloorM, kConsoleFrontM),
                    {inner, kConsoleTopM, kConsoleFrontM},
                    {inner, top.y, top.z},
                    {inner, kFloorM, top.z - 0.03}},
                   kHornetGray);
        solid.face({glm::dvec3(inner, top.y, top.z),
                    {side * 0.450, top.y, top.z},
                    {side * 0.420, 0.815, -3.44},
                    {inner, 0.815, -3.44}},
                   kHornetGray);
        for (const double y : {0.32, 0.42, 0.52, 0.62}) { // Bolts along the inner side.
            const double z = kConsoleFrontM - 0.02 - std::max(y - kConsoleTopM, 0.0) * 0.65;
            solid.rod({{inner, y, z}, {inner - side * 0.002, y, z}}, 0.0042, kFastener, 8);
        }
    }
    // Left: gear handle in its slot, and stripes at its side.
    solid.set_frame(f18_surface(Surface::kLeftAux));
    solid.box({mm(-136, 226), 0.0024}, {mm(-122, 296), 0.0032}, kBlack);
    for (int i = 0; i < 9; ++i) {
        const double y = 228.0 + 7.5 * i;
        solid.box({mm(-116, y), 0.0022}, {mm(-110, y + 7.5), 0.0028}, i % 2 == 0 ? kHazardYellow : kBlack);
    }
    add_dial(solid, mm(-122, 84), 0.0185, "BRAKE", {"0", "1", "2", "3", "4"}, -120.0, 120.0, 60.0);
    // The handle for emergency and parking brake: a yellow wing on a stem.
    solid.set_frame(solid.frame() * glm::translate(glm::dmat4(1.0), glm::dvec3(mm(-78, 84), 0.0)) *
                    glm::rotate(glm::dmat4(1.0), glm::radians(-20.0), glm::dvec3(0.0, 0.0, 1.0)));
    solid.cylinder({0.0, 0.0}, 0.0, 0.0180, 0.0100, 0.0085, kMetal, 20);
    solid.loft({{{-0.030, 0.0, 0.0200}, {0.0, 0.0045, 0.0}, {0.0, 0.0, 0.0030}, 3.0},
                {{-0.018, 0.0, 0.0210}, {0.0, 0.0085, 0.0}, {0.0, 0.0, 0.0055}, 3.0},
                {{0.018, 0.0, 0.0210}, {0.0, 0.0085, 0.0}, {0.0, 0.0, 0.0055}, 3.0},
                {{0.030, 0.0, 0.0200}, {0.0, 0.0045, 0.0}, {0.0, 0.0, 0.0030}, 3.0}},
               kLoopYellow, 4, 24);
    // Right: height over the ground, and the pressure of the hydraulics.
    solid.set_frame(f18_surface(Surface::kRightAux));
    add_dial(solid, mm(48, 146), 0.0290, "ALT|FT", {"0", "1", "2", "3", "4", "6", "8", "10", "30", "50"}, 0.0,
             330.0, -14.0);
    add_dial(solid, mm(40, 72), 0.0205, "HYD|PRESS", {"0", "1", "2", "3", "4", "5"}, -130.0, 130.0, 26.0);
}

/// Between the legs: the post under the display, the floor in front of the seat, and the boot of the stick.
void add_center(SolidBuilder& solid) {
    solid.set_frame(f18_surface(Surface::kPedestal));
    solid.box({mm(-84, -196), -0.060}, {mm(84, -4), -0.0005}, kHornetGray);
    for (const double x : {-0.098, 0.098}) { // Ears of the frame behind it.
        solid.box({x - 0.014, -0.060, -0.050}, {x + 0.014, -0.030, -0.040}, kHornetGray);
    }
    solid.set_frame(glm::dmat4(1.0));
    solid.skin({ring({0.0, 0.760, -3.500}, {0.068, 0.0, 0.0}, {0.0, 0.0, 0.034}, 8.0),
                ring({0.0, 0.470, -3.560}, {0.068, 0.0, 0.0}, {0.0, 0.0, 0.034}, 8.0),
                ring({0.0, kFloorM, -3.580}, {0.090, 0.0, 0.0}, {0.0, 0.0, 0.050}, 8.0)},
               kHornetGray);
    // On the post: dispensers and the cabin altimeter.
    solid.set_frame(turned_to({0.0, 0.600, -3.497}, -11.0));
    solid.box({mm(-62, -52), 0.0}, {mm(62, 66), 0.0030}, kPlateBlack);
    add_dial(solid, mm(-32, 8), 0.0230, "CABIN|ALT", {"0", "10", "20", "30", "40", "50"}, 0.0, 300.0, 4.0);
    solid.box({mm(6, -18), 0.0030}, {mm(54, 32), 0.0036}, kBlack);
    for (const auto& [x, y] : {std::pair{20.0, 18.0}, std::pair{40.0, 18.0}, std::pair{20.0, -4.0}}) {
        solid.cylinder(mm(x, y), 0.0036, 0.0060, 0.0058, 0.0055, kKnobGray, 6);
        solid.rod({{x * 0.001, y * 0.001, 0.006}, {x * 0.001, y * 0.001 + 0.004, 0.018}}, 0.0022, kMetal, 10);
    }
    solid.text(mm(30, 42), 0.0032, 0.0036, "DISPENSER", kLettering);
    solid.text(mm(30, 27.5), 0.0038, 0.0028, "ECM", kLettering);
    solid.set_frame(glm::dmat4(1.0));
    for (const double side : {-1.0, 1.0}) { // Grates on the floor at both sides of the stick.
        for (int i = 0; i < 9; ++i) {
            const double x = side * (0.030 + 0.0062 * i);
            solid.box({x - 0.0018, kFloorM, -3.500}, {x + 0.0018, kFloorM + 0.016, -3.420}, kBlack);
        }
    }
    solid.skin({ring({0.0, kFloorM, -3.310}, {0.084, 0.0, 0.0}, {0.0, 0.0, 0.084}, 6.0),
                ring({0.0, kFloorM + 0.014, -3.310}, {0.078, 0.0, 0.0}, {0.0, 0.0, 0.078}, 6.0)},
               kHornetGray);
    solid.skin({ring({0.0, kFloorM + 0.012, -3.310}, {0.064, 0.0, 0.0}, {0.0, 0.0, 0.064}, 4.0),
                ring({0.0, kFloorM + 0.050, -3.310}, {0.030, 0.0, 0.0}, {0.0, 0.0, 0.030})},
               kRubber);
}

void add_consoles(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    for (const double side : {-1.0, 1.0}) {
        const double inner = side * kConsoleInnerM;
        const double outer = side * 0.545;
        solid.box({std::min(inner, outer), kFloorM, kConsoleFrontM},
                  {std::max(inner, outer), kConsoleTopM, kConsoleRearM}, kHornetGray);
        solid.box({std::min(inner, outer), kFloorM, kConsoleRearM},
                  {std::max(inner, outer), kConsoleTopM + 0.04, kBulkheadM}, kWall);
        solid.rod(
            {{inner, kConsoleTopM - 0.005, kConsoleFrontM}, {inner, kConsoleTopM - 0.005, kConsoleRearM}},
            0.0060, kHornetGray, 12);
        for (int i = 0; i < 11; ++i) {
            const double z = kConsoleFrontM + 0.035 + 0.078 * i;
            solid.rod({{inner, 0.446, z}, {inner - side * 0.0016, 0.446, z}}, 0.0034, kFastener, 8);
        }
    }
    // The dark base that the panels are screwed to.
    for (const double side : {-1.0, 1.0}) {
        solid.set_frame(f18_surface(side < 0.0 ? Surface::kLeftConsole : Surface::kRightConsole));
        solid.box({std::min(side * 0.010, side * 0.268), -0.845, 0.0},
                  {std::max(side * 0.010, side * 0.268), -0.004, 0.0006}, kPlateBlack);
    }
    // Left: the throttles run in two slots between brushes.
    solid.set_frame(f18_surface(Surface::kLeftConsole));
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
    for (const double corner : {x - 50.0, x + 49.0}) {
        for (const double y : {-362.0, -222.0, -80.0}) {
            add_screw_head(solid, mm(corner, y), 0.0060, 0.0034, kFastener);
        }
    }
    add_cover(solid, mm(-136, -786), mm(122, 52), 0.0006, kPlateBlack, 4, 2);
    add_cover(solid, mm(-222, -112), mm(40, 100), 0.0006, kPlateBlack, 2, 4);
    solid.set_frame(f18_surface(Surface::kRightConsole));
    add_cover(solid, mm(136, -680), mm(122, 155), 0.0006, kPlateBlack, 4, 4);
    add_cover(solid, mm(222, -270), mm(40, 64), 0.0006, kPlateBlack, 2, 3);
    add_cover(solid, mm(222, -430), mm(40, 88), 0.0006, kPlateBlack, 2, 3);
}

/// A Martin-Baker seat: green wool with a gap for the stick, yellow and black handles, a box for the head.
void add_ejection_seat(SolidBuilder& solid) {
    constexpr double kHalfM = 0.236;
    solid.set_frame(glm::dmat4(1.0));
    for (const double side : {-1.0, 1.0}) {
        const double outer = side * kHalfM;
        const double inner = side * (kHalfM - 0.018);
        solid.set_frame(glm::dmat4(glm::dvec4(0.0, 0.0, -1.0, 0.0), glm::dvec4(0.0, 1.0, 0.0, 0.0),
                                   glm::dvec4(1.0, 0.0, 0.0, 0.0), glm::dvec4(0.0, 0.0, 0.0, 1.0)));
        solid.plate({{2.52, kFloorM + 0.02},
                     {3.10, kFloorM + 0.02},
                     {3.15, 0.44},
                     {3.15, 0.500},
                     {3.12, 0.530},
                     {2.90, 0.545},
                     {2.74, 0.600},
                     {2.62, 0.640},
                     {2.56, 0.640}},
                    std::min(outer, inner), std::max(outer, inner), kBucket);
        solid.set_frame(glm::dmat4(1.0));
        solid.rod({{side * 0.227, 0.440, -3.151},
                   {side * 0.227, 0.500, -3.151},
                   {side * 0.227, 0.530, -3.120},
                   {side * 0.227, 0.545, -2.900},
                   {side * 0.227, 0.600, -2.740}},
                  0.0105, kBucket, 12);
    }
    solid.box({-0.218, kFloorM + 0.02, -3.10}, {0.218, 0.455, -2.70}, kBucket);
    for (const double side : {-1.0, 1.0}) {
        solid.loft({{{side * 0.137, 0.462, -3.142}, {0.050, 0.0, 0.0}, {0.0, 0.012, 0.0}, 3.0},
                    {{side * 0.136, 0.474, -3.132}, {0.078, 0.0, 0.0}, {0.0, 0.030, 0.0}, 4.5},
                    {{side * 0.136, 0.482, -3.090}, {0.082, 0.0, 0.0}, {0.0, 0.040, 0.0}, 5.0},
                    {{side * 0.136, 0.476, -3.000}, {0.083, 0.0, 0.0}, {0.0, 0.042, 0.0}, 5.0},
                    {{side * 0.136, 0.470, -2.940}, {0.083, 0.0, 0.0}, {0.0, 0.042, 0.0}, 5.0}},
                   kGreenWool, 4, 40);
    }
    solid.loft({{{0.0, 0.468, -2.985}, {0.216, 0.0, 0.0}, {0.0, 0.020, 0.0}, 8.0},
                {{0.0, 0.468, -2.970}, {0.219, 0.0, 0.0}, {0.0, 0.040, 0.0}, 7.0},
                {{0.0, 0.462, -2.860}, {0.219, 0.0, 0.0}, {0.0, 0.041, 0.0}, 7.0},
                {{0.0, 0.460, -2.770}, {0.214, 0.0, 0.0}, {0.0, 0.040, 0.0}, 7.0}},
               kGreenWool, 4, 48);
    // The back, along its rails.
    const glm::dmat4 back = glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, 0.45, -2.78)),
                                        glm::radians(30.0), glm::dvec3(1.0, 0.0, 0.0));
    solid.set_frame(back);
    solid.box({-0.205, 0.0, 0.03}, {0.205, 0.76, 0.12}, kBucket);
    solid.loft({{{0.0, 0.030, 0.010}, {0.160, 0.0, 0.0}, {0.0, 0.0, -0.014}, 3.5},
                {{0.0, 0.050, 0.000}, {0.188, 0.0, 0.0}, {0.0, 0.0, -0.036}, 3.4},
                {{0.0, 0.300, -0.004}, {0.190, 0.0, 0.0}, {0.0, 0.0, -0.046}, 3.2},
                {{0.0, 0.560, 0.000}, {0.180, 0.0, 0.0}, {0.0, 0.0, -0.036}, 3.4},
                {{0.0, 0.590, 0.010}, {0.150, 0.0, 0.0}, {0.0, 0.0, -0.012}, 3.5}},
               kGreenCloth, 4, 40);
    solid.loft({{{0.0, 0.610, 0.040}, {0.150, 0.0, 0.0}, {0.0, 0.0, -0.060}, 7.0},
                {{0.0, 0.640, 0.035}, {0.158, 0.0, 0.0}, {0.0, 0.0, -0.078}, 7.0},
                {{0.0, 0.850, 0.030}, {0.155, 0.0, 0.0}, {0.0, 0.0, -0.080}, 7.0},
                {{0.0, 0.900, 0.045}, {0.135, 0.0, 0.0}, {0.0, 0.0, -0.055}, 7.0}},
               kBucket, 3, 36);
    solid.loft({{{0.0, 0.680, -0.046}, {0.090, 0.0, 0.0}, {0.0, 0.0, -0.012}, 5.0},
                {{0.0, 0.700, -0.052}, {0.104, 0.0, 0.0}, {0.0, 0.0, -0.022}, 5.0},
                {{0.0, 0.830, -0.052}, {0.102, 0.0, 0.0}, {0.0, 0.0, -0.022}, 5.0},
                {{0.0, 0.850, -0.046}, {0.088, 0.0, 0.0}, {0.0, 0.0, -0.012}, 5.0}},
               Paint{0.045, 0.030, 0.018, 0.0, Finish::kRubber}, 3, 32);
    const auto strap = [&](const std::vector<glm::dvec3>& path, double half_m, const glm::dvec3& thick) {
        std::vector<std::vector<glm::dvec3>> rings;
        rings.reserve(path.size());
        for (const glm::dvec3& at : path) {
            rings.push_back(ring(at, {half_m, 0.0, 0.0}, thick, 8.0, 16));
        }
        solid.skin(rings, kStrap);
    };
    for (const double side : {-1.0, 1.0}) {
        solid.box({side * 0.222 - 0.014, -0.12, 0.09}, {side * 0.222 + 0.014, 0.96, 0.135}, kMetal);
        strap({{side * 0.072, 0.680, -0.072},
               {side * 0.080, 0.600, -0.054},
               {side * 0.090, 0.440, -0.056},
               {side * 0.098, 0.300, -0.056},
               {side * 0.106, 0.120, -0.052}},
              0.0215, {0.0, 0.0, -0.0016});
        solid.box({side * 0.088 - 0.027, 0.440, -0.064}, {side * 0.088 + 0.027, 0.470, -0.057}, kMetal);
    }
    solid.set_frame(glm::dmat4(1.0));
    for (const double side : {-1.0, 1.0}) { // The lap belt, open.
        strap({{side * 0.205, 0.520, -2.800},
               {side * 0.185, 0.522, -2.850},
               {side * 0.150, 0.524, -2.900},
               {side * 0.120, 0.526, -2.945}},
              0.0230, {0.0, 0.0016, 0.0});
        solid.set_frame(glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(side * 0.112, 0.526, -2.965)),
                                    side * -0.5, glm::dvec3(0.0, 1.0, 0.0)));
        solid.box({-0.026, 0.0, -0.024}, {0.026, 0.0075, 0.024}, kMetal);
        solid.box({-0.014, 0.0070, -0.014}, {0.014, 0.0100, 0.012}, kDarkMetal);
        solid.set_frame(glm::dmat4(1.0));
    }
    // The handle to eject lies in front of the gap: a flat loop, yellow with black bands.
    constexpr int kLoop = 24;
    std::vector<glm::dvec3> loop;
    loop.reserve(kLoop + 1);
    for (int i = 0; i <= kLoop; ++i) {
        const double angle = 2.0 * std::numbers::pi * i / kLoop;
        const double c = std::cos(angle);
        const double s = std::sin(angle);
        const double x = 0.048 * std::copysign(std::pow(std::abs(c), 0.6), c);
        const double along = 0.5 + 0.5 * std::copysign(std::pow(std::abs(s), 0.7), s);
        loop.emplace_back(x, 0.452 + 0.048 * along, -3.128 - 0.028 * along);
    }
    for (int i = 0; i < kLoop; ++i) {
        const auto k = static_cast<std::size_t>(i);
        solid.rod({loop.at(k), loop.at(k + 1)}, 0.0078, i % 4 < 2 ? kLoopYellow : kBlack, 12);
    }
    // On the right of the seat: armed or safe, and the handle that leaves the seat by hand.
    const auto striped = [&](const glm::dvec3& front, const glm::dvec3& rear, std::string_view words) {
        solid.set_frame(lying(glm::mix(front, rear, 0.5), {-0.35, 1.0, 0.0}, rear - front));
        const double half = glm::distance(front, rear) / 2.0;
        solid.box({-half, -0.0130, -0.006}, {half, 0.0130, 0.006}, kLoopYellow);
        const auto bars = static_cast<int>(half / 0.0075);
        for (int i = 0; i < bars; ++i) {
            const double x = -half + 0.0075 + 0.0150 * i;
            for (const double y : {-0.0104, 0.0104}) {
                solid.line({x - 0.0024, y - 0.0022}, {x + 0.0024, y + 0.0022}, 0.0062, 0.0042, kBlack);
            }
        }
        solid.text({0.0, 0.0}, 0.0063, 0.0066, words, kBlack);
    };
    striped({0.247, 0.548, -3.085}, {0.247, 0.558, -3.005}, "ARMED");
    striped({0.247, 0.572, -2.925}, {0.247, 0.592, -2.795}, "MANUAL OVERRIDE");
}

// The lights of the gear are on the instrument panel, over each other with those of the flaps.
struct GearLight {
    glm::dvec2 at_mm;
    std::string_view word;
};
constexpr std::array<GearLight, 3> kGearLights{
    {{{-279.0, -309.0}, "NOSE"}, {{-289.0, -319.0}, "LEFT"}, {{-269.0, -319.0}, "RIGHT"}}};

void add_gear_lights(SolidBuilder& solid, bool lit) {
    solid.set_frame(f18_surface(Surface::kMain));
    for (const GearLight& light : kGearLights) {
        const glm::dvec2 middle = light.at_mm * 0.001;
        const glm::dvec2 half = mm(9.2, 4.2);
        if (lit) {
            solid.box({middle - half + 0.0010, 0.0050}, {middle + half - 0.0010, 0.0056},
                      paint_from(0x28D848, kLampGlow));
            solid.text(middle, 0.0058, 0.0028, light.word, kBlack);
        } else {
            solid.box({middle - half, 0.0}, {middle + half, 0.0048}, kBlack);
            solid.text(middle, 0.0050, 0.0028, light.word, dimmed(kLettering, 0.45));
        }
    }
}

constexpr glm::dvec3 kColumnFootM{0.0, 0.265, -3.31};
constexpr glm::dvec3 kGripM{0.0, 0.560, -3.245};
/// The grip is that of the F-16C, which comes from the F-4 as this one does, but upright and in the middle.
const glm::dmat4 kGripPlace = glm::translate(glm::dmat4(1.0), kGripM) *
                              glm::rotate(glm::dmat4(1.0), glm::radians(12.0), glm::dvec3(0.0, 1.0, 0.0)) *
                              glm::translate(glm::dmat4(1.0), glm::dvec3(-0.2965, -0.545, 3.205));

core::MeshData stick() {
    SolidBuilder solid;
    solid.rod({kColumnFootM, kGripM - glm::dvec3(0.0, 0.10, 0.03), kGripM + glm::dvec3(0.0, 0.012, 0.0)},
              0.0165, Paint{0.10, 0.105, 0.11, 0.0, Finish::kMetal}, 18);
    solid.rod({kGripM - glm::dvec3(0.0, 0.062, 0.012), kGripM - glm::dvec3(0.0, 0.040, 0.008)}, 0.0230,
              kMetal, 20);
    core::MeshData stick = solid.take();
    const core::MeshData grip = moved(cockpit_part(CockpitPart::kStick), kGripPlace);
    const auto first = static_cast<std::uint32_t>(stick.positions.size());
    stick.positions.insert(stick.positions.end(), grip.positions.begin(), grip.positions.end());
    stick.normals.insert(stick.normals.end(), grip.normals.begin(), grip.normals.end());
    stick.uvs.insert(stick.uvs.end(), grip.uvs.begin(), grip.uvs.end());
    stick.colors.insert(stick.colors.end(), grip.colors.begin(), grip.colors.end());
    stick.indices.reserve(stick.indices.size() + grip.indices.size());
    for (const std::uint32_t index : grip.indices) {
        stick.indices.push_back(first + index);
    }
    return stick;
}

} // namespace

glm::dmat4 f18_surface(Surface surface) {
    if (surface == Surface::kPedestal) {
        // The third display hangs between the knees, more upright than in the others: the stick needs room.
        return turned_to({0.0, 0.930, -3.458}, 14.0);
    }
    return body_from_surface(surface);
}

void add_f18_structure(SolidBuilder& solid, const HudGlass& glass) {
    add_walls(solid);
    add_bow(solid);
    add_side_fittings(solid);
    add_panel(solid);
    add_compass(solid);
    add_deck(solid, kDeck);
    add_combiner(solid, glass);
    add_side_panels(solid);
    add_center(solid);
    add_consoles(solid);
    add_gear_lights(solid, false);
    add_ejection_seat(solid);
    add_pedal_rails(solid);
}

glm::dmat4 f18_gear_hinge() {
    return glm::translate(f18_surface(Surface::kLeftAux), glm::dvec3(mm(-129, 261), -0.012));
}

core::MeshData f18_part(CockpitPart part) {
    SolidBuilder solid;
    switch (part) {
    case CockpitPart::kThrottle:
        solid.set_frame(f18_surface(Surface::kLeftConsole) *
                        glm::translate(glm::dmat4(1.0), glm::dvec3(mm(kThrottleMm, -222), 0.0085)) *
                        glm::rotate(glm::dmat4(1.0), glm::radians(90.0), glm::dvec3(1.0, 0.0, 0.0)));
        add_barrel_throttles(solid, 0.052);
        return solid.take();
    case CockpitPart::kStick:
        return stick();
    case CockpitPart::kGearHandle:
    case CockpitPart::kGearHandleLight:
        return moved(cockpit_part(part), f18_gear_hinge() * glm::inverse(f16c_gear_hinge()));
    case CockpitPart::kGearLights:
        add_gear_lights(solid, true);
        return solid.take();
    default:
        return cockpit_part(part);
    }
}

PartPose f18_part_pose(CockpitPart part, const CockpitReadings& readings, double local_time_h) {
    const PartPose found = cockpit_part_pose(part, readings, local_time_h);
    switch (part) {
    case CockpitPart::kGearHandle:
    case CockpitPart::kGearHandleLight:
        return moved(found, f18_gear_hinge() * glm::inverse(f16c_gear_hinge()));
    case CockpitPart::kStick: {
        const auto about = [](double angle_rad, const glm::dvec3& axis) {
            return glm::rotate(glm::translate(glm::dmat4(1.0), kColumnFootM), angle_rad, axis) *
                   glm::translate(glm::dmat4(1.0), -kColumnFootM);
        };
        PartPose stick;
        stick.motion = about(readings.hands.pitch * glm::radians(10.0), {1.0, 0.0, 0.0}) *
                       about(-readings.hands.roll * glm::radians(12.0), {0.0, 0.0, 1.0});
        return stick;
    }
    default:
        return found;
    }
}

} // namespace circuit::game

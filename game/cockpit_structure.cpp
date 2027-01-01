#include "game/cockpit_mesh.h"
#include "game/cockpit_paint.h"
#include "game/cockpit_panels.h"
#include "game/cockpit_pieces.h"
#include "game/solid_builder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <utility>

namespace circuit::game {
namespace {

/// The opening in f16c_lod0.glb, measured from its mesh, and the width inside 0.5 m above the aircraft's
/// origin.
constexpr std::array<TubStation, 11> kStations = {{
    {-4.10, 0.258, 0.627, 0.310},
    {-3.90, 0.363, 0.599, 0.360},
    {-3.65, 0.432, 0.573, 0.415},
    {-3.35, 0.484, 0.546, 0.475},
    {-3.05, 0.497, 0.558, 0.541},
    {-2.75, 0.500, 0.583, 0.560},
    {-2.45, 0.491, 0.623, 0.575},
    {-2.15, 0.472, 0.675, 0.490},
    {-1.85, 0.447, 0.733, 0.455},
    {-1.55, 0.409, 0.814, 0.415},
    {-1.31, 0.340, 0.914, 0.345},
}};
constexpr double kFloorM = kCockpitFloorM;
constexpr double kConsoleTopM = 0.48;
constexpr double kConsoleFrontM = -3.21;
constexpr double kConsoleRearM = -2.36;
constexpr double kConsoleInnerM = 0.262;
constexpr double kBulkheadM = -2.15; ///< Behind the seat.

/// A point of the drawing of the instrument panel, in metres on that surface.
constexpr glm::dvec2 on_main(double x_px, double y_px) {
    constexpr double kPixelsPerMeter = 2750.0;
    return {(x_px - 2118.0) / kPixelsPerMeter, (905.0 - y_px) / kPixelsPerMeter};
}

void add_instrument_panel(SolidBuilder& solid) {
    solid.set_frame(body_from_surface(Surface::kMain));
    solid.plate({on_main(1100, 1718), on_main(1415, 1718), on_main(1440, 1636), on_main(1480, 1588),
                 on_main(1820, 1588), on_main(1860, 1636), on_main(2376, 1636), on_main(2416, 1588),
                 on_main(2756, 1588), on_main(2796, 1636), on_main(2821, 1718), on_main(3136, 1718),
                 on_main(3122, 1646), on_main(2985, 1588), on_main(2935, 1206), on_main(2655, 920),
                 on_main(1581, 920),  on_main(1301, 1206), on_main(1251, 1588), on_main(1114, 1646)},
                -0.012, 0.0, kPanelGray);

    // Drawn forward and down to the edge of the opening.
    add_glareshield(solid, {on_main(1078, 1646), on_main(1115, 1586), on_main(1255, 1586),
                            on_main(1300, 1206), on_main(1578, 908), on_main(2658, 908), on_main(2936, 1206),
                            on_main(2981, 1586), on_main(3121, 1586), on_main(3158, 1646)});
}

/// Closes the space behind the instruments, so that nobody looks through it at the inside of the skin.
void add_deck(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    // Three edges across, then from their ends down to the edge of the opening, inside the canopy.
    const std::array<glm::dvec3, 3> deck = {{{0.40, 0.858, -3.43}, {0.40, 0.70, -3.70}, {0.24, 0.62, -4.09}}};
    const std::array<glm::dvec3, 3> sill = {
        {{0.462, 0.55, -3.43}, {0.415, 0.575, -3.70}, {0.25, 0.60, -4.09}}};
    const auto mirrored = [](const glm::dvec3& point) { return glm::dvec3(-point.x, point.y, point.z); };
    for (std::size_t i = 0; i + 1 < deck.size(); ++i) {
        solid.skin({{mirrored(deck.at(i)), deck.at(i)}, {mirrored(deck.at(i + 1)), deck.at(i + 1)}}, kBlack,
                   false);
        solid.skin({{deck.at(i), sill.at(i)}, {deck.at(i + 1), sill.at(i + 1)}}, kDarkGray, false);
        solid.skin({{mirrored(deck.at(i)), mirrored(sill.at(i))},
                    {mirrored(deck.at(i + 1)), mirrored(sill.at(i + 1))}},
                   kDarkGray, false);
    }
}

void add_center(SolidBuilder& solid) {
    // The block with the integrated control panel, and the projector of the head-up display above it.
    solid.set_frame(body_from_surface(Surface::kIcp));
    solid.box({-0.074, -0.128, -0.07}, {0.074, 0.004, -0.0005}, kBlack);
    solid.box({-0.080, -0.10, -0.20}, {0.080, 0.022, -0.02}, kGlareshield);
    // The dark recess below it, and the pedestal.
    solid.set_frame(body_from_surface(Surface::kPedestal));
    solid.box({-0.088, -0.062, -0.08}, {0.088, 0.03, -0.02}, kBlack);
    solid.plate({{-0.0755, -0.353},
                 {0.0755, -0.353},
                 {0.093, -0.318},
                 {0.093, -0.06},
                 {-0.093, -0.06},
                 {-0.093, -0.318}},
                -0.06, -0.0005, kPanelGray);
    // Air outlet at its foot.
    solid.box({-0.036, -0.385, -0.03}, {0.036, -0.314, 0.018}, kPanelGray);
    solid.set_frame(solid.frame() * glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, -0.349, 0.018)));
    solid.turned(std::array<glm::dvec2, 4>{{{0.029, 0.0}, {0.029, 0.006}, {0.021, 0.006}, {0.017, -0.004}}},
                 kDarkGray);
    solid.cylinder({0.0, 0.0}, -0.01, -0.003, 0.018, 0.018, kBlack);

    solid.set_frame(glm::dmat4(1.0));
    solid.skin({ring({0.0, 0.67, -3.345}, {0.075, 0.0, 0.0}, {0.0, 0.0, 0.045}, 8.0),
                ring({0.0, kFloorM, -3.36}, {0.085, 0.0, 0.0}, {0.0, 0.0, 0.06}, 8.0)},
               kPanelGray);
}

void add_head_up_display(SolidBuilder& solid) {
    add_combiner(solid, hud_glass());
    // Indexers for angle of attack and nose wheel steering, one on each side.
    solid.set_frame(body_from_surface(Surface::kMain));
    for (const double middle : {-0.119, 0.116}) {
        solid.box({middle - 0.014, -0.004, 0.0}, {middle + 0.014, 0.064, 0.035}, kBlack);
        solid.box({middle - 0.022, -0.012, -0.03}, {middle + 0.022, 0.006, 0.03}, kGlareshield);
    }
}

void add_side_equipment(SolidBuilder& solid) {
    add_side_stick_box(solid);
    solid.set_frame(glm::dmat4(1.0));
    // Rail and friction wheel of the throttle, at the outer edge of the left console.
    solid.box({-0.494, kConsoleTopM, -3.17}, {-0.478, kConsoleTopM + 0.006, -2.89}, kDarkGray);
    solid.set_frame(
        glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(-0.530, kConsoleTopM - 0.035, -3.02)),
                    glm::radians(90.0), glm::dvec3(0.0, 1.0, 0.0)));
    solid.cylinder({0.0, 0.0}, -0.008, 0.008, 0.046, 0.046, kKnobGray, 32);

    // Canopy jettison handle on the left wall, yellow and black.
    solid.set_frame(glm::dmat4(1.0));
    for (int i = 0; i < 6; ++i) {
        const double z = -2.80 + 0.013 * i;
        solid.box({-0.512, 0.512, z}, {-0.498, 0.526, z + 0.013}, i % 2 == 0 ? kYellow : kBlack);
    }
    // Hose to the oxygen mask and the pressure suit, from the left console to the seat.
    solid.rod({{-0.30, kConsoleTopM, -2.53},
               {-0.29, 0.53, -2.53},
               {-0.265, 0.56, -2.56},
               {-0.245, 0.58, -2.62},
               {-0.235, 0.60, -2.70}},
              0.014, kHose, 12);
    // Cover for the map case at the inner edge of the right console, and the utility light.
    solid.box({0.264, kConsoleTopM, -2.70}, {0.315, kConsoleTopM + 0.012, -2.42}, kLightGray);
    solid.set_frame(glm::translate(glm::dmat4(1.0), glm::dvec3(0.500, 0.533, -2.72)));
    solid.cylinder({0.0, 0.0}, -0.05, 0.04, 0.014, 0.014, kBlack);
    solid.cylinder({0.0, 0.0}, 0.04, 0.05, 0.015, 0.012, kRed);
    add_pedal_rails(solid);
}

} // namespace

void add_fittings(SolidBuilder& solid, std::span<const TubStation> stations);

void add_tub(SolidBuilder& solid, std::span<const TubStation> stations) {
    solid.set_frame(glm::dmat4(1.0));
    solid.set_casts_shadow(false);
    // Side walls from the sill down to the floor, and the floor.
    for (const double side : {-1.0, 1.0}) {
        std::vector<std::vector<glm::dvec3>> rings;
        for (const TubStation& at : stations) {
            const double low = at.z_m > kBulkheadM - 0.01 ? at.sill_height_m - 0.06 : kFloorM;
            const double knee = std::max(low, 0.46);
            rings.push_back({{side * (at.sill_half_m - 0.004), at.sill_height_m + 0.004, at.z_m},
                             {side * (at.sill_half_m + 0.004), at.sill_height_m - 0.03, at.z_m},
                             {side * at.wall_half_m, knee, at.z_m},
                             {side * at.wall_half_m, low, at.z_m},
                             {0.0, low, at.z_m}});
        }
        for (std::size_t i = 0; i + 1 < rings.size(); ++i) {
            for (std::size_t j = 0; j < 4; ++j) { // Flat pieces: the edges between them are sharp.
                solid.skin({{rings[i][j], rings[i][j + 1]}, {rings[i + 1][j], rings[i + 1][j + 1]}},
                           kPanelGray, false);
            }
        }
    }
    solid.set_casts_shadow(true);
    const TubStation& front = stations.front();
    solid.face({glm::dvec3(-front.wall_half_m, kFloorM, front.z_m),
                {front.wall_half_m, kFloorM, front.z_m},
                {front.sill_half_m, front.sill_height_m, front.z_m},
                {-front.sill_half_m, front.sill_height_m, front.z_m}},
               kPanelGray);
    solid.box({-0.545, kFloorM, kBulkheadM}, {0.545, 0.68, kBulkheadM + 0.02}, kPanelGray);
    // Strips on the floor, for the heels.
    for (const double x : {-kPedalApartM, kPedalApartM}) {
        solid.box({x - 0.06, kFloorM, -3.85}, {x + 0.06, kFloorM + 0.004, -3.25}, kRubber);
        for (int i = 0; i < 24; ++i) {
            const double z = -3.84 + 0.025 * i;
            solid.box({x - 0.055, kFloorM + 0.0035, z}, {x + 0.055, kFloorM + 0.0065, z + 0.010}, kRubber);
        }
    }
    solid.set_casts_shadow(false);
    add_fittings(solid, stations);
    solid.set_casts_shadow(true);
}

void add_console_bodies(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    for (const double side : {-1.0, 1.0}) {
        const double inner = side * kConsoleInnerM;
        const double outer = side * 0.543;
        solid.box({std::min(inner, outer), kFloorM, kConsoleFrontM},
                  {std::max(inner, outer), kConsoleTopM, kConsoleRearM}, kPanelGray);
        // The rounded edge that the pilot's legs touch.
        solid.rod(
            {{inner, kConsoleTopM - 0.005, kConsoleFrontM}, {inner, kConsoleTopM - 0.005, kConsoleRearM}},
            0.006, kPanelGray);
        // Behind the consoles.
        solid.box({std::min(inner, outer), kFloorM, kConsoleRearM},
                  {std::max(inner, outer), kConsoleTopM + 0.04, kBulkheadM}, kPanelGray);
    }
    // Under the auxiliary consoles, down to the floor.
    for (const Surface surface : {Surface::kLeftAux, Surface::kRightAux}) {
        const double side = surface == Surface::kLeftAux ? -1.0 : 1.0;
        const glm::dvec3 top(body_from_surface(surface) * glm::dvec4(0.0, 0.33, 0.0, 1.0));
        const double inner = side * kConsoleInnerM;
        solid.face({glm::dvec3(inner, kFloorM, kConsoleFrontM),
                    {inner, kConsoleTopM, kConsoleFrontM},
                    {inner, top.y, top.z},
                    {inner, kFloorM, top.z}},
                   kPanelGray);
        // From there to the foot of the instrument panel.
        solid.face({glm::dvec3(inner, top.y, top.z),
                    {side * 0.40, top.y, top.z},
                    {side * 0.379, 0.845, -3.42},
                    {inner, 0.845, -3.42}},
                   kPanelGray);
    }
}

void add_glareshield(SolidBuilder& solid, const std::vector<glm::dvec2>& outline) {
    struct Slice {
        double z_m;
        double width;
        double height;
    };
    const glm::dmat4 body = body_from_surface(Surface::kMain);
    std::vector<std::vector<glm::dvec3>> rings;
    std::vector<glm::dvec3> inner;
    std::vector<glm::dvec3> lip;
    const glm::dvec2 middle = on_main(2118, 1500);
    for (const glm::dvec2& point : outline) {
        const glm::dvec2 inside = point + glm::normalize(middle - point) * 0.008;
        lip.emplace_back(body * glm::dvec4(point, 0.045, 1.0));
        inner.emplace_back(body * glm::dvec4(inside, 0.045, 1.0));
    }
    solid.set_frame(glm::dmat4(1.0));
    rings.push_back(lip);
    for (const Slice& slice : {Slice{-3.56, 0.97, 0.98}, Slice{-3.80, 0.72, 0.79}, Slice{-4.03, 0.5, 0.42},
                               Slice{-4.18, 0.32, 0.18}}) {
        std::vector<glm::dvec3> ring_points;
        ring_points.reserve(lip.size());
        for (const glm::dvec3& point : lip) {
            ring_points.emplace_back(point.x * slice.width, 0.62 + (point.y - 0.62) * slice.height,
                                     slice.z_m);
        }
        rings.push_back(ring_points);
    }
    for (std::size_t i = 0; i + 1 < rings.size(); ++i) {
        for (std::size_t j = 0; j + 1 < outline.size(); ++j) {
            solid.skin({{rings[i][j], rings[i][j + 1]}, {rings[i + 1][j], rings[i + 1][j + 1]}}, kGlareshield,
                       false);
        }
    }
    std::vector<glm::dvec3> back;
    back.reserve(inner.size());
    for (const glm::dvec3& point : inner) {
        back.push_back(point + glm::dvec3(body * glm::dvec4(0.0, 0.0, -0.05, 0.0)));
    }
    for (std::size_t j = 0; j + 1 < outline.size(); ++j) {
        solid.skin({{lip[j], lip[j + 1]}, {inner[j], inner[j + 1]}}, kGlareshield, false);
        solid.skin({{inner[j], inner[j + 1]}, {back[j], back[j + 1]}}, kGlareshield, false);
    }
}

void add_combiner(SolidBuilder& solid, const HudGlass& glass) {
    const glm::dvec3 normal = glm::cross(glass.right, glass.up);
    solid.set_frame(glm::dmat4(glm::dvec4(glass.right, 0.0), glm::dvec4(glass.up, 0.0),
                               glm::dvec4(normal, 0.0), glm::dvec4(glass.center, 1.0)));
    const double beside = glass.half_width_m - 0.079; // More than the F-16C has.
    for (const double sign : {-1.0, 1.0}) {
        const auto side = [&](double x) { return sign * (x + beside); };
        solid.skin({ring({side(0.086), 0.062, 0.0}, {0.005, 0.0, 0.0}, {0.0, 0.0, 0.007}, 5.0, 12),
                    ring({side(0.091), 0.0, -0.004}, {0.007, 0.0, 0.0}, {0.0, 0.0, 0.012}, 5.0, 12),
                    ring({side(0.095), -0.05, -0.012}, {0.008, 0.0, 0.0}, {0.0, 0.0, 0.022}, 5.0, 12),
                    ring({side(0.088), -0.105, -0.02}, {0.008, 0.0, 0.0}, {0.0, 0.0, 0.03}, 5.0, 12)},
                   kDarkMetal);
    }
    // The rim of the glass.
    const double x = glass.half_width_m;
    const double y = glass.half_height_m;
    solid.rod({{-x, -y, 0.0},
               {-x, y - 0.006, 0.0},
               {-x / 2, y - 0.0015, 0.0},
               {0.0, y, 0.0},
               {x / 2, y - 0.0015, 0.0},
               {x, y - 0.006, 0.0},
               {x, -y, 0.0}},
              0.0012, kDarkMetal, 6);
}

void add_seat(SolidBuilder& solid, SeatHandles handles) {
    // ACES II: 20 inches wide at the seat, 16 at the back, whose rails lean 30 degrees. The rest is
    // estimated from pictures.
    constexpr double kHalfSeatM = 0.254;
    constexpr double kHalfBackM = 0.203;
    solid.set_frame(glm::dmat4(1.0));
    for (const double side : {-1.0, 1.0}) {
        const double outer = side * kHalfSeatM;
        const double inner = side * (kHalfSeatM - 0.022);
        // The side of the bucket, seen from the right: x to the front, y up.
        solid.set_frame(glm::dmat4(glm::dvec4(0.0, 0.0, -1.0, 0.0), glm::dvec4(0.0, 1.0, 0.0, 0.0),
                                   glm::dvec4(1.0, 0.0, 0.0, 0.0), glm::dvec4(0.0, 0.0, 0.0, 1.0)));
        solid.plate({{2.55, kFloorM + 0.02},
                     {3.13, kFloorM + 0.02},
                     {3.165, 0.47},
                     {3.170, 0.525},
                     {3.155, 0.545},
                     {3.05, 0.560},
                     {2.88, 0.580},
                     {2.70, 0.600}},
                    std::min(outer, inner), std::max(outer, inner), kSeatGray);
        solid.set_frame(glm::dmat4(1.0));
        // Folded edge along its top, worn by every boot that climbed in.
        solid.rod({{side * 0.243, 0.470, -3.166},
                   {side * 0.243, 0.527, -3.170},
                   {side * 0.243, 0.547, -3.153},
                   {side * 0.243, 0.562, -3.05},
                   {side * 0.243, 0.582, -2.88},
                   {side * 0.243, 0.602, -2.70}},
                  0.0125, kSeatGray, 14);
        for (int i = 0; i < 6; ++i) {
            solid.rod({{side * 0.243, 0.5735 + 0.0115 * (i - 1), -2.97 + 0.075 * (i - 1)},
                       {side * 0.243, 0.5775 + 0.0115 * (i - 1), -2.9695 + 0.075 * (i - 1)}},
                      0.0042, kMetal, 8);
        }
    }
    solid.box({-0.232, kFloorM + 0.02, -3.12}, {0.232, 0.46, -2.72}, kSeatGray);
    // The survival kit's lid in front, and the wool on top: two long pads for the thighs, a dip between them.
    solid.box({-0.228, 0.40, -3.160}, {0.228, 0.462, -3.10}, kSeatGray);
    for (const double side : {-1.0, 1.0}) {
        solid.loft({{{side * 0.112, 0.470, -3.168}, {0.060, 0.0, 0.0}, {0.0, 0.010, 0.0}, 2.6},
                    {{side * 0.114, 0.487, -3.160}, {0.106, 0.0, 0.0}, {0.0, 0.032, 0.0}, 3.2},
                    {{side * 0.114, 0.496, -3.110}, {0.115, 0.0, 0.0}, {0.0, 0.046, 0.0}, 3.0},
                    {{side * 0.114, 0.482, -2.990}, {0.116, 0.0, 0.0}, {0.0, 0.046, 0.0}, 2.8},
                    {{side * 0.114, 0.464, -2.860}, {0.116, 0.0, 0.0}, {0.0, 0.044, 0.0}, 2.8},
                    {{side * 0.114, 0.458, -2.760}, {0.114, 0.0, 0.0}, {0.0, 0.040, 0.0}, 2.8}},
                   kCushion, 4, 36);
    }
    // The back, along its rails.
    const glm::dmat4 back = glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, 0.45, -2.80)),
                                        glm::radians(30.0), glm::dvec3(1.0, 0.0, 0.0));
    solid.set_frame(back);
    solid.box({-kHalfBackM, 0.0, 0.03}, {kHalfBackM, 0.74, 0.12}, kSeatGray);
    for (const auto& [low, high] : {std::pair{0.030, 0.275}, std::pair{0.285, 0.590}}) {
        const double middle = (low + high) / 2.0;
        solid.loft({{{0.0, low, 0.010}, {0.165, 0.0, 0.0}, {0.0, 0.0, -0.012}, 3.5},
                    {{0.0, low + 0.018, 0.000}, {0.192, 0.0, 0.0}, {0.0, 0.0, -0.036}, 3.2},
                    {{0.0, middle, -0.006}, {0.196, 0.0, 0.0}, {0.0, 0.0, -0.046}, 3.0},
                    {{0.0, high - 0.018, 0.000}, {0.192, 0.0, 0.0}, {0.0, 0.0, -0.036}, 3.2},
                    {{0.0, high, 0.010}, {0.165, 0.0, 0.0}, {0.0, 0.0, -0.012}, 3.5}},
                   kCushion, 4, 36);
    }
    // Parachute container with the headrest, and the pads on both sides of the head.
    constexpr Paint kContainer{0.055, 0.060, 0.050, 0.0, Finish::kCloth};
    solid.loft({{{0.0, 0.595, 0.045}, {0.180, 0.0, 0.0}, {0.0, 0.0, -0.060}, 6.0},
                {{0.0, 0.625, 0.042}, {0.190, 0.0, 0.0}, {0.0, 0.0, -0.078}, 6.0},
                {{0.0, 0.800, 0.035}, {0.185, 0.0, 0.0}, {0.0, 0.0, -0.085}, 6.0},
                {{0.0, 0.900, 0.050}, {0.160, 0.0, 0.0}, {0.0, 0.0, -0.065}, 6.0},
                {{0.0, 0.925, 0.060}, {0.140, 0.0, 0.0}, {0.0, 0.0, -0.045}, 6.0}},
               kContainer, 3, 36);
    solid.loft({{{0.0, 0.690, -0.046}, {0.085, 0.0, 0.0}, {0.0, 0.0, -0.010}, 4.0},
                {{0.0, 0.705, -0.050}, {0.100, 0.0, 0.0}, {0.0, 0.0, -0.022}, 4.0},
                {{0.0, 0.830, -0.050}, {0.098, 0.0, 0.0}, {0.0, 0.0, -0.022}, 4.0},
                {{0.0, 0.845, -0.044}, {0.084, 0.0, 0.0}, {0.0, 0.0, -0.010}, 4.0}},
               Paint{0.030, 0.031, 0.030, 0.0, Finish::kRubber}, 3, 32);
    for (const double side : {-1.0, 1.0}) {
        solid.box({side * 0.215 - 0.012, -0.12, 0.10}, {side * 0.215 + 0.012, 0.95, 0.135}, kMetal);
        // Shoulder straps with their adjusters, over the back and down to the lap belt.
        const auto strap = [&](const std::vector<glm::dvec3>& path, double half_m) {
            std::vector<std::vector<glm::dvec3>> rings;
            rings.reserve(path.size());
            for (const glm::dvec3& at : path) {
                rings.push_back(ring(at, {half_m, 0.0, 0.0}, {0.0, 0.0, -0.0016}, 8.0, 16));
            }
            solid.skin(rings, kStrap);
        };
        strap({{side * 0.070, 0.690, -0.072},
               {side * 0.078, 0.620, -0.058},
               {side * 0.085, 0.560, -0.048},
               {side * 0.090, 0.440, -0.056},
               {side * 0.095, 0.300, -0.052},
               {side * 0.100, 0.180, -0.056},
               {side * 0.105, 0.090, -0.058}},
              0.0225);
        solid.box({side * 0.090 - 0.030, 0.425, -0.066}, {side * 0.090 + 0.030, 0.431, -0.056}, kMetal);
        solid.box({side * 0.090 - 0.030, 0.455, -0.066}, {side * 0.090 + 0.030, 0.461, -0.056}, kMetal);
        for (const double x : {-0.0285, 0.0285}) {
            solid.box({side * 0.090 + x - 0.0022, 0.425, -0.066}, {side * 0.090 + x + 0.0022, 0.461, -0.056},
                      kMetal);
        }
    }
    solid.set_frame(glm::dmat4(1.0));
    // The lap belt lies open on the wool, a buckle at each end.
    for (const double side : {-1.0, 1.0}) {
        const std::array<glm::dvec3, 5> middle{{{side * 0.226, 0.520, -2.830},
                                                {side * 0.190, 0.523, -2.865},
                                                {side * 0.140, 0.529, -2.900},
                                                {side * 0.095, 0.531, -2.925},
                                                {side * 0.060, 0.525, -2.940}}};
        std::vector<std::vector<glm::dvec3>> rings;
        for (std::size_t i = 0; i < middle.size(); ++i) {
            const glm::dvec3 along =
                glm::normalize(middle.at(std::min(i + 1, middle.size() - 1)) - middle.at(i == 0 ? 0 : i - 1));
            const glm::dvec3 width = glm::normalize(glm::cross(along, glm::dvec3(0.0, 1.0, 0.0)));
            rings.push_back(ring(middle.at(i), width * 0.0215, glm::cross(width, along) * 0.0016, 8.0, 16));
        }
        solid.skin(rings, kStrap);
        solid.set_frame(glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(side * 0.050, 0.527, -2.945)),
                                    side * -0.45, glm::dvec3(0.0, 1.0, 0.0)));
        solid.box({-0.022, 0.0, -0.026}, {0.022, 0.0070, 0.026}, kMetal);
        solid.box({-0.013, 0.0068, -0.016}, {0.013, 0.0095, 0.012}, kDarkMetal);
        solid.set_frame(glm::dmat4(1.0));
    }
    constexpr Paint kHandle{0.70, 0.40, 0.015, 0.0, Finish::kPolymer};
    if (handles == SeatHandles::kSides) {
        // A band that rises from the front corner of each side and comes down again behind it.
        const std::array<glm::dvec2, 7> path{{{0.535, -3.166},
                                              {0.566, -3.160},
                                              {0.590, -3.138},
                                              {0.600, -3.100},
                                              {0.598, -3.050},
                                              {0.588, -3.005},
                                              {0.566, -2.975}}};
        for (const double side : {-1.0, 1.0}) {
            std::vector<SolidBuilder::Section> band;
            band.reserve(path.size());
            for (std::size_t i = 0; i < path.size(); ++i) {
                const glm::dvec2 along =
                    glm::normalize(path.at(std::min(i + 1, path.size() - 1)) - path.at(i == 0 ? 0 : i - 1));
                band.push_back({{side * 0.243, path.at(i).x, path.at(i).y},
                                {side * 0.0045, 0.0, 0.0},
                                glm::dvec3(0.0, along.y, -along.x) * (side * 0.0115),
                                5.0});
            }
            solid.loft(band, kHandle, 4, 20);
            solid.set_frame(glm::dmat4(glm::dvec4(0.0, 0.0, side, 0.0), glm::dvec4(0.0, 1.0, 0.0, 0.0),
                                       glm::dvec4(-side, 0.0, 0.0, 0.0),
                                       glm::dvec4(side * 0.2382, 0.5975, -3.070, 1.0)));
            solid.text({0.0, 0.0}, 0.0002, 0.0075, "PULL TO EJECT", kBlack);
            solid.set_frame(glm::dmat4(1.0));
        }
    } else {
        // Ejection handle between the legs: a wide flat loop on a stem, striped.
        solid.loft({{{0.0, 0.470, -3.168}, {0.016, 0.0, 0.0}, {0.0, 0.0, 0.0060}, 4.0},
                    {{0.0, 0.530, -3.180}, {0.012, 0.0, 0.0}, {0.0, 0.0, 0.0050}, 4.0},
                    {{0.0, 0.578, -3.186}, {0.011, 0.0, 0.0}, {0.0, 0.0, 0.0050}, 4.0}},
                   kHandle, 4, 24);
        const std::array<glm::dvec3, 12> loop{{{0.0, 0.578, -3.186},
                                               {-0.040, 0.578, -3.186},
                                               {-0.062, 0.584, -3.187},
                                               {-0.071, 0.600, -3.189},
                                               {-0.064, 0.617, -3.192},
                                               {-0.040, 0.624, -3.193},
                                               {0.0, 0.626, -3.193},
                                               {0.040, 0.624, -3.193},
                                               {0.064, 0.617, -3.192},
                                               {0.071, 0.600, -3.189},
                                               {0.062, 0.584, -3.187},
                                               {0.040, 0.578, -3.186}}};
        std::vector<SolidBuilder::Section> sections;
        for (std::size_t i = 0; i <= loop.size(); ++i) {
            const glm::dvec3 along =
                glm::normalize(loop.at((i + 1) % loop.size()) - loop.at((i + loop.size() - 1) % loop.size()));
            const glm::dvec3 flat(0.0, 0.0, 0.0085);
            sections.push_back(
                {loop.at(i % loop.size()), flat, glm::normalize(glm::cross(along, flat)) * 0.0045, 3.0});
        }
        solid.loft(sections, kHandle, 5, 16);
        for (const double x : {-0.034, -0.017, 0.0, 0.017, 0.034}) {
            solid.box({x - 0.0042, 0.6205 - 9.0 * x * x * 0.2, -3.2022},
                      {x + 0.0042, 0.6308 - 9.0 * x * x * 0.2, -3.1838}, kBlack);
        }
    }
    // Safety lever on the left: a flat striped blade.
    for (int i = 0; i < 6; ++i) {
        solid.loft(
            {{{-0.243, 0.574 + 0.0150 * i, -3.095 - 0.0055 * i}, {0.0038, 0.0, 0.0}, {0.0, 0.0, 0.0110}, 5.0},
             {{-0.243, 0.5886 + 0.0150 * i, -3.1004 - 0.0055 * i},
              {0.0038, 0.0, 0.0},
              {0.0, 0.0, 0.0110},
              5.0}},
            i % 2 == 0 ? kHandle : kBlack, 1, 16);
    }
}

/// What makes the sides of a real one busy: the bolted rail of the canopy, ribs, and wires in their clamps.
void add_fittings(SolidBuilder& solid, std::span<const TubStation> stations) {
    solid.set_frame(glm::dmat4(1.0));
    // A point on the wall, `share` of the way from the knee (0) up to the sill (1), a little inside it.
    const auto on_wall = [&](double side, double z, double share, double inside) {
        std::size_t i = 0;
        while (i + 2 < stations.size() && stations[i + 1].z_m < z) {
            ++i;
        }
        const TubStation& a = stations[i];
        const TubStation& b = stations[i + 1];
        const double t = std::clamp((z - a.z_m) / (b.z_m - a.z_m), 0.0, 1.0);
        const double sill = glm::mix(a.sill_half_m, b.sill_half_m, t) + 0.004;
        const double height = glm::mix(a.sill_height_m, b.sill_height_m, t) - 0.03;
        const double wall = glm::mix(a.wall_half_m, b.wall_half_m, t);
        return glm::dvec3(side * (glm::mix(wall, sill, share) - inside), glm::mix(0.46, height, share), z);
    };
    constexpr double kFront = -3.95;
    constexpr double kRear = -2.10;
    for (const double side : {-1.0, 1.0}) {
        std::vector<glm::dvec3> lower;
        std::vector<glm::dvec3> upper;
        for (int i = 0; i <= 24; ++i) {
            const double z = kFront + (kRear - kFront) * i / 24.0;
            upper.push_back(on_wall(side, z, 1.0, 0.004) + glm::dvec3(0.0, 0.026, 0.0));
            lower.push_back(on_wall(side, z, 1.0, 0.010) - glm::dvec3(0.0, 0.004, 0.0));
        }
        solid.rod(upper, 0.0060, kRubber, 10); // The seal that the canopy closes on.
        solid.rod(lower, 0.0070, kSeatGray, 10);
        for (int i = 0; i < 31; ++i) {
            const glm::dvec3 at = on_wall(side, kFront + 0.06 * i, 1.0, 0.003) + glm::dvec3(0.0, 0.011, 0.0);
            solid.rod({at, at - glm::dvec3(side * 0.0035, 0.0, 0.0)}, 0.0042, kMetal, 6);
        }
        // Ribs of the fuselage, and between them the wires.
        for (const double z : {-3.58, -3.30, -3.02, -2.74, -2.46, -2.20}) {
            solid.loft({{on_wall(side, z, 0.0, 0.003), {0.0, 0.0, 0.009}, {0.006, 0.0, 0.0}, 6.0},
                        {on_wall(side, z, 0.95, 0.003), {0.0, 0.0, 0.009}, {0.006, 0.0, 0.0}, 6.0}},
                       kPanelGray, 2, 16);
        }
        constexpr std::array<Paint, 4> kWires{{{0.010, 0.010, 0.011, 0.0, Finish::kRubber},
                                               {0.16, 0.15, 0.12, 0.0, Finish::kCloth},
                                               {0.010, 0.010, 0.011, 0.0, Finish::kRubber},
                                               {0.045, 0.050, 0.055, 0.0, Finish::kCloth}}};
        for (std::size_t wire = 0; wire < kWires.size(); ++wire) {
            const double share = 0.44 + 0.085 * static_cast<double>(wire);
            const double radius = wire == 1 ? 0.0052 : 0.0036;
            std::vector<glm::dvec3> path;
            for (int i = 0; i <= 36; ++i) {
                const double z = -3.62 + 1.40 * i / 36.0;
                // Clamped at every second rib and slack between.
                const double slack =
                    0.05 * std::sin((z + 3.58) / 0.28 * 3.14159) * (wire % 2 == 0 ? 1.0 : 0.5);
                path.push_back(on_wall(side, z, share + slack, 0.016));
            }
            solid.rod(path, radius, kWires.at(wire), 8);
        }
        for (const double z : {-3.58, -3.30, -3.02, -2.74, -2.46}) {
            solid.loft({{on_wall(side, z, 0.38, 0.014), {0.0, 0.0, 0.0055}, {0.0085, 0.0, 0.0}, 4.0},
                        {on_wall(side, z, 0.76, 0.014), {0.0, 0.0, 0.0055}, {0.0085, 0.0, 0.0}, 4.0}},
                       kMetal, 2, 16);
        }
    }
    // Rivets and a stiffener along the inner sides of the consoles, and screws in the floor.
    for (const double side : {-1.0, 1.0}) {
        const double x = side * (kConsoleInnerM - 0.001);
        for (int i = 0; i < 16; ++i) {
            const double z = kConsoleFrontM + 0.02 + 0.054 * i;
            for (const double y : {0.455, 0.285}) {
                solid.rod({{x, y, z}, {x - side * 0.0022, y, z}}, 0.0034, kMetal, 6);
            }
        }
        solid.box({std::min(x, x - side * 0.006), 0.365, kConsoleFrontM + 0.01},
                  {std::max(x, x - side * 0.006), 0.380, kConsoleRearM}, kPanelGray);
    }
    for (const double x : {-0.13, 0.13}) {
        for (int i = 0; i < 9; ++i) {
            const double z = -3.90 + 0.08 * i;
            solid.rod({{x, kFloorM, z}, {x, kFloorM + 0.002, z}}, 0.0045, kMetal, 6);
        }
    }
}

void add_side_stick_box(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    solid.skin({ring({0.2965, kConsoleTopM - 0.01, -3.20}, {0.033, 0.0, 0.0}, {0.0, 0.0, 0.075}, 6.0, 24),
                ring({0.2965, 0.535, -3.205}, {0.033, 0.0, 0.0}, {0.0, 0.0, 0.050}, 6.0, 24),
                ring({0.2965, 0.55, -3.205}, {0.029, 0.0, 0.0}, {0.0, 0.0, 0.034}, 4.0, 24)},
               kPanelGray);
    // Armrest behind it, and the wrist rest.
    solid.skin({ring({0.300, 0.545, -3.02}, {0.030, 0.0, 0.0}, {0.0, 0.014, 0.0}, 4.0, 24),
                ring({0.302, 0.550, -2.92}, {0.038, 0.0, 0.0}, {0.0, 0.017, 0.0}, 4.0, 24),
                ring({0.302, 0.545, -2.76}, {0.036, 0.0, 0.0}, {0.0, 0.016, 0.0}, 4.0, 24)},
               kCushion);
    solid.rod({{0.302, 0.54, -2.88}, {0.302, 0.47, -2.88}}, 0.012, kMetal);
}

void add_pedal_rails(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    for (const double x : {-kPedalApartM, kPedalApartM}) {
        solid.rod({{x, 0.315, -4.08}, {x, 0.315, -3.66}}, 0.011, kMetal);
    }
    solid.rod({{-0.25, 0.315, -4.06}, {0.25, 0.315, -4.06}}, 0.014, kLightGray);
}

core::MeshData cockpit_structure() {
    SolidBuilder solid;
    add_tub(solid, kStations);
    add_console_bodies(solid);
    add_instrument_panel(solid);
    add_deck(solid);
    add_center(solid);
    add_head_up_display(solid);
    add_seat(solid);
    add_side_equipment(solid);
    add_panels(solid);
    return solid.take();
}

} // namespace circuit::game

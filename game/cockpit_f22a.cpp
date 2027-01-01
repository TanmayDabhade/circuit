#include "game/cockpit_design.h"
#include "game/cockpit_paint.h"
#include "game/cockpit_panels.h"
#include "game/cockpit_pieces.h"
#include "game/glass_displays.h"
#include "game/solid_builder.h"

#include <algorithm>
#include <array>
#include <glm/ext/matrix_transform.hpp>
#include <vector>

namespace circuit::game {
namespace {

// Sizes of the displays and the glass are published, the arrangement is read from photographs and
// descriptions, and the rest is estimated: docs/reference/F22A.md. Everything here is around an eye where
// that of the F-16C is, so that both share the seat, the consoles and the hand controls; kToF22 moves it into
// the F-22A.

constexpr glm::dvec3 kEyeBodyM{0.0, 1.03, -6.90};
const glm::dmat4 kToF22 = glm::translate(glm::dmat4(1.0), kEyeBodyM - kPilotEyeBodyM);

glm::dmat4 f22_body_from_surface(Surface surface) {
    return kToF22 * body_from_surface(surface);
}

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

constexpr double kInchMm = 25.4;
constexpr glm::uvec2 kSheetPx{800, 684};
constexpr std::array<GlassDisplay, 6> kDisplays{{
    // Primary multifunction display, 8 by 8 inches, and three secondary ones, 6.25 by 6.25.
    {Surface::kMain,
     {0.0, -217.0},
     {8 * kInchMm, 8 * kInchMm},
     {0, 0},
     {384, 384},
     GlassPage::kSituation,
     true},
    {Surface::kMain,
     {-211.0, -206.0},
     {6.25 * kInchMm, 6.25 * kInchMm},
     {384, 0},
     {300, 300},
     GlassPage::kAttitude,
     true},
    {Surface::kMain,
     {211.0, -206.0},
     {6.25 * kInchMm, 6.25 * kInchMm},
     {0, 384},
     {300, 300},
     GlassPage::kEngines,
     true},
    {Surface::kPedestal,
     {0.0, -318.0},
     {6.25 * kInchMm, 6.25 * kInchMm},
     {300, 384},
     {300, 300},
     GlassPage::kStores,
     true},
    // Up-front displays, 4 inches wide and 3 high.
    {Surface::kMain,
     {-121.0, -50.0},
     {4 * kInchMm, 3 * kInchMm},
     {600, 384},
     {200, 150},
     GlassPage::kCautions,
     false},
    {Surface::kMain,
     {121.0, -50.0},
     {4 * kInchMm, 3 * kInchMm},
     {600, 534},
     {200, 150},
     GlassPage::kRadios,
     false},
}};

struct Items {
    std::vector<CockpitItem> items;
    std::vector<PageKey> page_keys;
};

const Items& all_items() {
    static const Items all = [] {
        Items made;
        for (std::size_t i = 0; i < kDisplays.size(); ++i) {
            add_bezel(kDisplays.at(i), i, made.items, made.page_keys);
        }
        constexpr std::uint32_t kRedLamp = 0xE83020;
        constexpr std::uint32_t kAmberLamp = 0xF0B020;
        const std::array others = std::to_array<CockpitItem>({
            // Integrated control panel.
            {Surface::kIcp, Kind::kPlate, 0.0, -55.0, 106.0, 92.0, 0.0, 1, ""},
            {Surface::kIcp, Kind::kLegendKey, -38.0, -19.0, 13.0, 9.5, 0.0, 0, "COM1"},
            {Surface::kIcp, Kind::kLegendKey, -19.0, -19.0, 13.0, 9.5, 0.0, 0, "COM2"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -19.0, 13.0, 9.5, 0.0, 0, "NAV"},
            {Surface::kIcp, Kind::kLegendKey, 19.0, -19.0, 13.0, 9.5, 0.0, 0, "STPT"},
            {Surface::kIcp, Kind::kLegendKey, 38.0, -19.0, 13.0, 9.5, 0.0, 0, "IFF"},
            {Surface::kIcp, Kind::kLegendKey, -19.0, -36.0, 11.0, 11.0, 0.0, 0, "1"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -36.0, 11.0, 11.0, 0.0, 0, "2"},
            {Surface::kIcp, Kind::kLegendKey, 19.0, -36.0, 11.0, 11.0, 0.0, 0, "3"},
            {Surface::kIcp, Kind::kLegendKey, -19.0, -52.0, 11.0, 11.0, 0.0, 0, "4"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -52.0, 11.0, 11.0, 0.0, 0, "5"},
            {Surface::kIcp, Kind::kLegendKey, 19.0, -52.0, 11.0, 11.0, 0.0, 0, "6"},
            {Surface::kIcp, Kind::kLegendKey, -19.0, -68.0, 11.0, 11.0, 0.0, 0, "7"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -68.0, 11.0, 11.0, 0.0, 0, "8"},
            {Surface::kIcp, Kind::kLegendKey, 19.0, -68.0, 11.0, 11.0, 0.0, 0, "9"},
            {Surface::kIcp, Kind::kLegendKey, -19.0, -84.0, 11.0, 11.0, 0.0, 0, "CLR"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -84.0, 11.0, 11.0, 0.0, 0, "0"},
            {Surface::kIcp, Kind::kLegendKey, 19.0, -84.0, 11.0, 11.0, 0.0, 0, "ENT"},
            {Surface::kIcp, Kind::kThumbwheel, -40.0, -42.0, 8.0, 20.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, -40.0, -57.0, 0.0, 2.6, 0.0, 0, "HUD"},
            {Surface::kIcp, Kind::kKnob, -40.0, -76.0, 15.0, -40.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, -40.0, -89.0, 0.0, 2.6, 0.0, 0, "BRT"},
            {Surface::kIcp, Kind::kLegendKey, 40.0, -42.0, 12.0, 20.0, 0.0, 0, "A/P"},
            {Surface::kIcp, Kind::kKnob, 40.0, -76.0, 15.0, 20.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, 40.0, -89.0, 0.0, 2.6, 0.0, 0, "VOL"},
            // Lights at both ends of the up-front displays.
            {Surface::kMain, Kind::kLamp, -196.0, -44.0, 34.0, 14.0, 0.0, kAmberLamp, "MASTER|CAUTION"},
            {Surface::kMain, Kind::kLamp, -196.0, -66.0, 34.0, 12.0, 0.0, kRedLamp, "FIRE LEFT"},
            {Surface::kMain, Kind::kLamp, 196.0, -44.0, 34.0, 14.0, 0.0, kRedLamp, "FIRE RIGHT"},
            {Surface::kMain, Kind::kLamp, 196.0, -66.0, 34.0, 12.0, 0.0, kRedLamp, "FIRE APU"},
            // Left of the pilot's knee: landing gear and emergency release.
            {Surface::kLeftAux, Kind::kPlate, -62.0, 262.0, 112.0, 118.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kText, -60.0, 313.0, 0.0, 3.4, 0.0, 0, "LANDING GEAR"},
            {Surface::kLeftAux, Kind::kButton, -100.0, 222.0, 17.0, 0.0, 0.0, 0xC82020, ""},
            {Surface::kLeftAux, Kind::kText, -94.0, 208.0, 0.0, 2.9, 0.0, 0, "EMER JETT"},
            {Surface::kLeftAux, Kind::kPlate, -62.0, 130.0, 112.0, 116.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kToggle, -95.0, 150.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -95.0, 166.0, 0.0, 3.0, 0.0, 0, "ARM"},
            {Surface::kLeftAux, Kind::kText, -95.0, 134.0, 0.0, 3.0, 0.0, 0, "SAFE"},
            {Surface::kLeftAux, Kind::kText, -95.0, 176.0, 0.0, 3.0, 0.0, 0, "MASTER"},
            {Surface::kLeftAux, Kind::kToggle, -62.0, 150.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -62.0, 166.0, 0.0, 3.0, 0.0, 0, "LAND"},
            {Surface::kLeftAux, Kind::kText, -62.0, 134.0, 0.0, 3.0, 0.0, 0, "TAXI"},
            {Surface::kLeftAux, Kind::kToggle, -29.0, 150.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -29.0, 166.0, 0.0, 3.0, 0.0, 0, "ANTISKID"},
            {Surface::kLeftAux, Kind::kText, -29.0, 134.0, 0.0, 3.0, 0.0, 0, "PARK"},
            {Surface::kLeftAux, Kind::kHazard, -62.0, 96.0, 84.0, 8.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kLever, -62.0, 84.0, 40.0, 9.0, 0.0, 0xE0A010, ""},
            {Surface::kLeftAux, Kind::kText, -62.0, 76.0, 0.0, 2.8, 0.0, 0, "CANOPY JETTISON"},
            // Right of the knee: air, oxygen, power.
            {Surface::kRightAux, Kind::kPlate, 62.0, 262.0, 112.0, 118.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kText, 62.0, 313.0, 0.0, 3.4, 0.0, 0, "AIR"},
            {Surface::kRightAux, Kind::kKnob, 32.0, 280.0, 22.0, -30.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 32.0, 261.0, 0.0, 3.0, 0.0, 0, "TEMP"},
            {Surface::kRightAux, Kind::kKnob, 88.0, 280.0, 22.0, 40.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 88.0, 261.0, 0.0, 3.0, 0.0, 0, "FLOW"},
            {Surface::kRightAux, Kind::kToggle, 32.0, 230.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 32.0, 215.0, 0.0, 3.0, 0.0, 0, "OXYGEN"},
            {Surface::kRightAux, Kind::kToggle, 88.0, 230.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 88.0, 215.0, 0.0, 3.0, 0.0, 0, "DEFOG"},
            {Surface::kRightAux, Kind::kPlate, 62.0, 130.0, 112.0, 116.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kToggle, 29.0, 150.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 29.0, 134.0, 0.0, 3.0, 0.0, 0, "BATTERY"},
            {Surface::kRightAux, Kind::kToggle, 62.0, 150.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 62.0, 134.0, 0.0, 3.0, 0.0, 0, "GEN L"},
            {Surface::kRightAux, Kind::kToggle, 95.0, 150.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 95.0, 134.0, 0.0, 3.0, 0.0, 0, "GEN R"},
            {Surface::kRightAux, Kind::kCard, 62.0, 100.0, 84.0, 38.0, 0.0, 0, ""},
            // Left console, outside and behind the throttles.
            {Surface::kLeftConsole, Kind::kPlate, -70.0, -65.0, 118.0, 110.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -70.0, -17.0, 0.0, 3.4, 0.0, 0, "FLIGHT CONTROLS"},
            {Surface::kLeftConsole, Kind::kKnob, -40.0, -45.0, 20.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -40.0, -62.0, 0.0, 3.0, 0.0, 0, "YAW TRIM"},
            {Surface::kLeftConsole, Kind::kToggle, -95.0, -45.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -95.0, -62.0, 0.0, 3.0, 0.0, 0, "RESET"},
            {Surface::kLeftConsole, Kind::kToggle, -40.0, -90.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -40.0, -106.0, 0.0, 3.0, 0.0, 0, "NOZZLES"},
            {Surface::kLeftConsole, Kind::kToggle, -95.0, -90.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -95.0, -106.0, 0.0, 3.0, 0.0, 0, "STEERING"},
            {Surface::kLeftConsole, Kind::kPlate, -140.0, -450.0, 250.0, 130.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -140.0, -394.0, 0.0, 3.4, 0.0, 0, "ENGINE START"},
            {Surface::kLeftConsole, Kind::kKnob, -50.0, -440.0, 24.0, 90.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -50.0, -460.0, 0.0, 3.0, 0.0, 0, "APU"},
            {Surface::kLeftConsole, Kind::kToggle, -100.0, -440.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -100.0, -460.0, 0.0, 3.0, 0.0, 0, "ENG L"},
            {Surface::kLeftConsole, Kind::kToggle, -140.0, -440.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -140.0, -460.0, 0.0, 3.0, 0.0, 0, "ENG R"},
            {Surface::kLeftConsole, Kind::kKnob, -190.0, -440.0, 24.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -190.0, -460.0, 0.0, 3.0, 0.0, 0, "FUEL FEED"},
            {Surface::kLeftConsole, Kind::kToggle, -238.0, -440.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -238.0, -460.0, 0.0, 3.0, 0.0, 0, "REFUEL"},
            // Right console, behind the stick.
            {Surface::kRightConsole, Kind::kPlate, 170.0, -120.0, 180.0, 190.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 170.0, -36.0, 0.0, 3.4, 0.0, 0, "LIGHTS"},
            {Surface::kRightConsole, Kind::kKnob, 115.0, -70.0, 20.0, 60.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 115.0, -88.0, 0.0, 3.0, 0.0, 0, "PANEL"},
            {Surface::kRightConsole, Kind::kKnob, 170.0, -70.0, 20.0, 60.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 170.0, -88.0, 0.0, 3.0, 0.0, 0, "FLOOD"},
            {Surface::kRightConsole, Kind::kKnob, 225.0, -70.0, 20.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 225.0, -88.0, 0.0, 3.0, 0.0, 0, "FORMATION"},
            {Surface::kRightConsole, Kind::kToggle, 115.0, -130.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 115.0, -146.0, 0.0, 3.0, 0.0, 0, "POSITION"},
            {Surface::kRightConsole, Kind::kToggle, 170.0, -130.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 170.0, -146.0, 0.0, 3.0, 0.0, 0, "BEACON"},
            {Surface::kRightConsole, Kind::kToggle, 225.0, -130.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 225.0, -146.0, 0.0, 3.0, 0.0, 0, "CANOPY"},
            {Surface::kRightConsole, Kind::kPlate, 140.0, -640.0, 250.0, 160.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 140.0, -570.0, 0.0, 3.4, 0.0, 0, "DATA CARTRIDGE"},
            {Surface::kRightConsole, Kind::kLegendKey, 140.0, -610.0, 60.0, 26.0, 0.0, 0, "EJECT"},
        });
        for (const CockpitItem& item : others) {
            made.items.push_back(item);
        }
        return made;
    }();
    return all;
}

constexpr glm::dvec2 kGearHandleMm{-32.0, 262.0};
constexpr std::array<glm::dvec2, 3> kGearLightsMm{{{-85.0, 290.0}, {-98.0, 268.0}, {-72.0, 268.0}}};

glm::dmat4 gear_hinge() {
    return glm::translate(body_from_surface(Surface::kLeftAux), glm::dvec3(kGearHandleMm * 0.001, -0.012));
}

core::MeshData moved(core::MeshData mesh, const glm::dmat4& by) {
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        mesh.positions[i] = glm::vec3(by * glm::dvec4(glm::dvec3(mesh.positions[i]), 1.0));
        mesh.normals[i] = glm::vec3(glm::dmat3(by) * glm::dvec3(mesh.normals[i]));
    }
    return mesh;
}

glm::dvec2 mm(double x, double y) {
    return glm::dvec2(x, y) * 0.001;
}

void add_panel(SolidBuilder& solid) {
    solid.set_frame(body_from_surface(Surface::kMain));
    solid.plate({mm(-318, -352), mm(318, -352), mm(318, -108), mm(222, -4), mm(-222, -4), mm(-318, -108)},
                -0.012, 0.0, kPanelGray);
    add_glareshield(solid,
                    {mm(-330, -300), mm(-328, -104), mm(-226, 4), mm(226, 4), mm(328, -104), mm(330, -300)});
    for (const Surface surface : {Surface::kLeftAux, Surface::kRightAux}) {
        const double side = surface == Surface::kLeftAux ? -1.0 : 1.0;
        solid.set_frame(body_from_surface(surface));
        std::vector<glm::dvec2> outline{mm(side * -1, 0),    mm(side * 262, 4),   mm(side * 244, 155),
                                        mm(side * 200, 272), mm(side * 137, 330), mm(side * -1, 330)};
        if (side < 0.0) {
            std::ranges::reverse(outline);
        }
        solid.plate(outline, -0.012, 0.0, kPanelGray);
    }
    // Under the integrated control panel, and the projector of the head-up display.
    solid.set_frame(body_from_surface(Surface::kIcp));
    solid.box({-0.054, -0.102, -0.07}, {0.054, -0.008, -0.0005}, kBlack);
    solid.box({-0.100, -0.030, -0.20}, {0.100, 0.024, -0.02}, kGlareshield);
    // The display between the knees stands on a foot.
    solid.set_frame(body_from_surface(Surface::kPedestal));
    solid.box({-0.100, -0.418, -0.05}, {0.100, -0.212, -0.0005}, kPanelGray);
    solid.set_frame(glm::dmat4(1.0));
    solid.skin({ring({0.0, 0.67, -3.33}, {0.080, 0.0, 0.0}, {0.0, 0.0, 0.045}, 8.0),
                ring({0.0, kCockpitFloorM, -3.36}, {0.085, 0.0, 0.0}, {0.0, 0.0, 0.06}, 8.0)},
               kPanelGray);
}

/// Black, from the instrument panel to the front edge of the canopy, a little above the edge of the opening.
void add_deck(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    constexpr std::array<glm::dvec3, 5> kEdge{{{0.452, 0.690, -3.43},
                                               {0.386, 0.700, -3.70},
                                               {0.312, 0.712, -3.98},
                                               {0.130, 0.752, -4.25},
                                               {0.004, 0.735, -4.42}}};
    constexpr std::array<double, 5> kMiddleM{0.80, 0.80, 0.79, 0.775, 0.74};
    for (std::size_t i = 0; i + 1 < kEdge.size(); ++i) {
        const glm::dvec3 near = kEdge.at(i);
        const glm::dvec3 far = kEdge.at(i + 1);
        for (const double side : {-1.0, 1.0}) {
            solid.skin({{{0.0, kMiddleM.at(i), near.z}, {side * near.x, near.y, near.z}},
                        {{0.0, kMiddleM.at(i + 1), far.z}, {side * far.x, far.y, far.z}}},
                       kGlareshield, false);
        }
    }
}

core::MeshData structure() {
    SolidBuilder solid;
    add_tub(solid, kStations);
    add_console_bodies(solid);
    add_panel(solid);
    add_deck(solid);
    HudGlass glass = f22a_cockpit().hud;
    glass.center -= kEyeBodyM - kPilotEyeBodyM;
    add_combiner(solid, glass);
    add_seat(solid);
    add_side_stick_box(solid);
    add_pedal_rails(solid);
    // Rail of the throttles.
    solid.set_frame(glm::dmat4(1.0));
    solid.box({-0.475, 0.48, -3.13}, {-0.375, 0.486, -2.85}, kDarkGray);
    darken_depths(solid.mesh());
    for (const CockpitItem& item : all_items().items) {
        add_static_item(solid, body_from_surface(item.surface), item);
    }
    // Guide of the gear handle and sockets of its lights.
    solid.set_frame(body_from_surface(Surface::kLeftAux));
    solid.box({mm(kGearHandleMm.x - 5, kGearHandleMm.y - 33), 0.002},
              {mm(kGearHandleMm.x + 5, kGearHandleMm.y + 33), 0.0032}, kBlack);
    for (const glm::dvec2& light : kGearLightsMm) {
        solid.cylinder(light * 0.001, 0.0, 0.004, 0.0065, 0.006, kBlack);
    }
    return moved(solid.take(), kToF22);
}

/// One handle for each engine, side by side.
void add_throttles(SolidBuilder& solid) {
    for (const double x : {-0.448, -0.402}) {
        solid.set_frame(glm::translate(glm::dmat4(1.0), glm::dvec3(x, 0.486, -2.99)));
        solid.skin({ring({0.0, 0.0, 0.0}, {0.006, 0.0, 0.0}, {0.0, 0.0, 0.017}, 4.0),
                    ring({0.0, 0.045, 0.004}, {0.007, 0.0, 0.0}, {0.0, 0.0, 0.014}, 4.0)},
                   kMetal);
        solid.skin({ring({0.0, 0.040, 0.004}, {0.015, 0.0, 0.0}, {0.0, 0.0, 0.022}, 3.0),
                    ring({0.0, 0.060, 0.002}, {0.0205, 0.0, 0.0}, {0.0, 0.0, 0.032}, 3.0),
                    ring({0.0, 0.095, -0.004}, {0.0205, 0.0, 0.0}, {0.0, 0.0, 0.034}, 3.0),
                    ring({0.0, 0.112, -0.008}, {0.015, 0.0, 0.0}, {0.0, 0.0, 0.024}, 3.0)},
                   kDarkGray);
    }
    // Switches under the thumb and the fingers.
    solid.set_frame(glm::translate(glm::dmat4(1.0), glm::dvec3(-0.402, 0.486, -2.99)));
    for (const auto& [y, z, paint] : {std::tuple{0.094, -0.014, kKnobGray}, std::tuple{0.088, 0.006, kMetal},
                                      std::tuple{0.072, -0.006, kRed}}) {
        solid.rod({{0.018, y, z}, {0.027, y, z}}, 0.0052, paint, 14);
    }
}

core::MeshData part(CockpitPart part) {
    SolidBuilder solid;
    switch (part) {
    case CockpitPart::kThrottle:
        add_throttles(solid);
        return moved(solid.take(), kToF22);
    case CockpitPart::kGearHandle:
    case CockpitPart::kGearHandleLight:
        // From where it is in the F-16C.
        return moved(cockpit_part(part), kToF22 * gear_hinge() * glm::inverse(f16c_gear_hinge()));
    case CockpitPart::kGearLights:
        solid.set_frame(body_from_surface(Surface::kLeftAux));
        for (const glm::dvec2& light : kGearLightsMm) {
            solid.cylinder(light * 0.001, 0.004, 0.0055, 0.0048, 0.0036, paint_from(0x30F050, kLampGlow));
        }
        return moved(solid.take(), kToF22);
    default:
        return moved(cockpit_part(part), kToF22);
    }
}

PartPose pose(CockpitPart part, const CockpitReadings& readings, double local_time_h) {
    PartPose found = cockpit_part_pose(part, readings, local_time_h);
    const bool handle = part == CockpitPart::kGearHandle || part == CockpitPart::kGearHandleLight;
    const glm::dmat4 place = handle ? kToF22 * gear_hinge() * glm::inverse(f16c_gear_hinge()) : kToF22;
    found.motion = place * found.motion * glm::inverse(place);
    return found;
}

constexpr std::array kParts{CockpitPart::kStick,           CockpitPart::kThrottle,   CockpitPart::kGearHandle,
                            CockpitPart::kGearHandleLight, CockpitPart::kGearLights, CockpitPart::kPedalLeft,
                            CockpitPart::kPedalRight};

constexpr std::array<int, kDisplays.size()> kFirstPages = [] {
    std::array<int, kDisplays.size()> pages{};
    for (std::size_t i = 0; i < pages.size(); ++i) {
        pages[i] = static_cast<int>(kDisplays[i].first_page);
    }
    return pages;
}();

} // namespace

const CockpitDesign& f22a_cockpit() {
    static const CockpitDesign design = [] {
        // 4.5 inches high and wider than that of the F-16C, as high above the panel.
        HudGlass glass = hud_glass();
        glass.center = glm::dvec3(kToF22 * glm::dvec4(0.0, 1.200, -3.42, 1.0));
        glass.half_width_m = 0.105;
        glass.half_height_m = 0.080;
        return CockpitDesign{
            .eye_body_m = kEyeBodyM,
            .hud = glass,
            .items = all_items().items,
            .body_from_surface = f22_body_from_surface,
            .body_from_gear_hinge = kToF22 * gear_hinge(),
            .parts = kParts,
            .structure = structure,
            .part = part,
            .part_pose = pose,
            .display_faces = [] { return glass_faces(kDisplays, kSheetPx, f22_body_from_surface); },
            .displays =
                [](const CockpitReadings& readings, double local_time_h, std::span<const int> pages) {
                    return glass_pictures(kDisplays, kSheetPx, 2, readings, local_time_h, pages);
                },
            .first_pages = kFirstPages,
            .page_keys = all_items().page_keys,
        };
    }();
    return design;
}

} // namespace circuit::game

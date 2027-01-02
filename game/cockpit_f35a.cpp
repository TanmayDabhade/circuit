#include "game/cockpit_design.h"
#include "game/cockpit_displays.h"
#include "game/cockpit_f35a_shapes.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_paint.h"
#include "game/cockpit_panels.h"
#include "game/cockpit_pieces.h"
#include "game/glass_displays.h"
#include "game/solid_builder.h"

#include <array>
#include <glm/ext/matrix_transform.hpp>
#include <vector>

namespace circuit::game {
namespace {

// The size of the display is published. Which switch is where is read from pictures of the aircraft and of a
// simulator of it: docs/reference/F35A.md. Everything is built around the eye of the F-16C's pilot, and
// kToF35 moves it.

constexpr glm::dvec3 kEyeBodyM{0.0, 0.98, -6.05};
const glm::dmat4 kToF35 = glm::translate(glm::dmat4(1.0), kEyeBodyM - kPilotEyeBodyM);

glm::dmat4 f35_body_from_surface(Surface surface) {
    return kToF35 * f35_surface(surface);
}

// One touch display, 20 by 8 inches: a strip along its top, and below it four parts next to each other. Each
// has a page, two small ones under it and the tabs that choose the page.
constexpr double kGlassWidthMm = 508.0;
constexpr double kGlassHeightMm = 203.2;
constexpr double kGlassTopMm = -24.0;
constexpr double kStripMm = 25.0;
constexpr double kPortalMm = kGlassWidthMm / 4.0;
constexpr double kPageHeightMm = 120.0;
constexpr double kSmallHeightMm = 48.0;
constexpr double kTabHeightMm = 8.5;
constexpr double kPageTopMm = kGlassTopMm - kStripMm;
constexpr double kSmallTopMm = kPageTopMm - kPageHeightMm;
constexpr double kTabMm = kSmallTopMm - kSmallHeightMm - 1.0 - kTabHeightMm / 2.0;
constexpr double portal_mm(std::size_t i) {
    return (static_cast<double>(i) - 1.5) * kPortalMm;
}
constexpr glm::uvec2 kSheetPx{1216, 648};
constexpr std::size_t kStandbyDisplay = 13;
constexpr std::array<GlassDisplay, kStandbyDisplay + 1> kDisplays = [] {
    constexpr std::array kPages{GlassPage::kSituation, GlassPage::kAttitude, GlassPage::kEngines,
                                GlassPage::kStores};
    constexpr std::array kSmallPages{
        GlassPage::kFlightControls, GlassPage::kCautions,  GlassPage::kSmallAttitude, GlassPage::kNavigation,
        GlassPage::kSmallEngine,    GlassPage::kSmallFuel, GlassPage::kSmallStores,   GlassPage::kRadios};
    std::array<GlassDisplay, kStandbyDisplay + 1> displays{};
    for (std::size_t i = 0; i < 4; ++i) {
        const auto column = static_cast<unsigned>(304 * i);
        displays.at(i) = {Surface::kMain,
                          {portal_mm(i), kPageTopMm - kPageHeightMm / 2.0},
                          {kPortalMm, kPageHeightMm},
                          {column, 64},
                          {304, 287},
                          kPages.at(i),
                          false,
                          true};
    }
    for (std::size_t i = 0; i < 8; ++i) {
        displays.at(4 + i) = {
            Surface::kMain,
            {(static_cast<double>(i) - 3.5) * kPortalMm / 2.0, kSmallTopMm - kSmallHeightMm / 2.0},
            {kPortalMm / 2.0, kSmallHeightMm},
            {static_cast<unsigned>(152 * i), 354},
            {152, 115},
            kSmallPages.at(i),
            false,
            true};
    }
    displays.at(12) = {Surface::kMain,
                       {0.0, kGlassTopMm - kStripMm / 2.0},
                       {kGlassWidthMm, kStripMm},
                       {0, 0},
                       {1216, 60},
                       GlassPage::kStatusStrip,
                       false,
                       true};
    // The backup instrument on the pedestal, which has a battery of its own.
    displays.at(kStandbyDisplay) = {Surface::kPedestal, {44.0, -80.0},        {54.0, 54.0}, {0, 472},
                                    {176, 176},         GlassPage::kAttitude, false,        true};
    return displays;
}();

struct Items {
    std::vector<CockpitItem> items;
    std::vector<PageKey> page_keys;
};

const Items& all_items() {
    static const Items all = [] {
        Items made;
        made.items.push_back({Surface::kMain, Kind::kWindow, 0.0, kGlassTopMm - kGlassHeightMm / 2.0,
                              kGlassWidthMm, kGlassHeightMm, 0.0, 0, ""});
        for (std::size_t i = 0; i < 4; ++i) {
            for (std::size_t key = 0; key < kPageKeys.size(); ++key) {
                made.page_keys.push_back({made.items.size(), i, static_cast<int>(key)});
                made.items.push_back({Surface::kMain, Kind::kTouchKey,
                                      portal_mm(i) + (static_cast<double>(key) - 2.0) * 25.0, kTabMm, 24.0,
                                      kTabHeightMm, 0.0, 0, kPageKeys.at(key)});
            }
        }
        constexpr std::uint32_t kPaleKnob = 0xB8BAB6;
        constexpr std::uint32_t kPaleKey = 0x9A9C9A;
        const std::array others = std::to_array<CockpitItem>({
            // Under the display: brightness of the visor and of the display.
            {Surface::kPedestal, Kind::kPlate, 0.0, -21.0, 178.0, 42.0, 0.0, 1, ""},
            {Surface::kPedestal, Kind::kText, -74.0, -8.0, 0.0, 2.8, 0.0, 0, "BRT"},
            {Surface::kPedestal, Kind::kRocker, -74.0, -21.0, 8.5, 18.0, 0.0, 0, ""},
            {Surface::kPedestal, Kind::kText, -58.0, -13.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kPedestal, Kind::kText, -50.0, -7.5, 0.0, 2.4, 0.0, 0, "NIGHT"},
            {Surface::kPedestal, Kind::kText, -35.0, -7.5, 0.0, 2.4, 0.0, 0, "AUTO"},
            {Surface::kPedestal, Kind::kText, -28.0, -13.0, 0.0, 2.4, 0.0, 0, "DAY"},
            {Surface::kPedestal, Kind::kKnob, -43.0, -21.0, 14.0, 20.0, 0.0, kPaleKnob, ""},
            {Surface::kPedestal, Kind::kText, -5.0, -4.5, 0.0, 2.6, 0.0, 0, "VIDEO"},
            {Surface::kPedestal, Kind::kText, -12.0, -8.6, 0.0, 2.4, 0.0, 0, "BRT"},
            {Surface::kPedestal, Kind::kRocker, -12.0, -21.0, 8.5, 18.0, 0.0, 0, ""},
            {Surface::kPedestal, Kind::kText, 2.0, -8.6, 0.0, 2.4, 0.0, 0, "CONT"},
            {Surface::kPedestal, Kind::kRocker, 2.0, -21.0, 8.5, 18.0, 0.0, 0, ""},
            {Surface::kPedestal, Kind::kText, -36.0, -36.5, 0.0, 3.2, 0.0, 0, "HMD"},
            {Surface::kPedestal, Kind::kText, 28.0, -11.0, 0.0, 2.4, 0.0, 0, "NIGHT"},
            {Surface::kPedestal, Kind::kText, 50.0, -11.0, 0.0, 2.4, 0.0, 0, "DAY"},
            {Surface::kPedestal, Kind::kKnob, 39.0, -21.0, 14.0, 20.0, 0.0, kPaleKnob, ""},
            {Surface::kPedestal, Kind::kText, 70.0, -8.0, 0.0, 2.8, 0.0, 0, "BRT"},
            {Surface::kPedestal, Kind::kRocker, 70.0, -21.0, 8.5, 18.0, 0.0, 0, ""},
            {Surface::kPedestal, Kind::kText, 54.0, -36.5, 0.0, 3.2, 0.0, 0, "MFD"},
            // Radios that work without the display, and the master arm.
            {Surface::kPedestal, Kind::kPlate, -44.0, -85.0, 88.0, 82.0, 0.0, 1, ""},
            {Surface::kPedestal, Kind::kText, -42.0, -48.5, 0.0, 3.0, 0.0, 0, "A"},
            {Surface::kPedestal, Kind::kKnob, -42.0, -60.0, 14.5, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kPedestal, Kind::kText, -68.0, -74.5, 0.0, 3.0, 0.0, 0, "B"},
            {Surface::kPedestal, Kind::kKnob, -68.0, -86.0, 14.5, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kPedestal, Kind::kText, -42.0, -95.5, 0.0, 2.8, 0.0, 0, "C/BUR"},
            {Surface::kPedestal, Kind::kKnob, -42.0, -107.0, 14.5, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kPedestal, Kind::kText, -17.0, -66.0, 0.0, 2.6, 0.0, 0, "MASTER"},
            {Surface::kPedestal, Kind::kText, -17.0, -70.5, 0.0, 2.6, 0.0, 0, "ARM"},
            {Surface::kPedestal, Kind::kToggle, -17.0, -84.0, 12.0, -1.0, 0.0, 0, "", true},
            {Surface::kPedestal, Kind::kText, -17.0, -98.0, 0.0, 2.6, 0.0, 0, "SAFE"},
            // Backup instrument.
            {Surface::kPedestal, Kind::kPlate, 44.0, -85.0, 84.0, 82.0, 0.0, 1, ""},
            {Surface::kPedestal, Kind::kWindow, 44.0, -80.0, 56.0, 56.0, 0.0, 0, ""},
            {Surface::kPedestal, Kind::kLegendKey, 30.0, -117.0, 15.0, 8.0, 0.0, kPaleKey, "ALIGN"},
            {Surface::kPedestal, Kind::kLegendKey, 49.0, -117.0, 15.0, 8.0, 0.0, kPaleKey, "BRT"},
            {Surface::kPedestal, Kind::kKnob, 74.0, -115.0, 12.0, 0.0, 0.0, kPaleKnob, ""},
            // Left of the display, inner strip: hook, landing gear and lights.
            {Surface::kLeftAux, Kind::kPlate, -34.0, 230.0, 56.0, 424.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kText, -34.0, 424.0, 0.0, 3.2, 0.0, 0, "HOOK/STOVL"},
            {Surface::kLeftAux, Kind::kLegendKey, -34.0, 408.0, 18.0, 16.0, 0.0, 0, "HOOK"},
            {Surface::kLeftAux, Kind::kText, -46.0, 300.0, 0.0, 3.4, 0.0, 0, "UP"},
            {Surface::kLeftAux, Kind::kColumnText, -13.0, 270.0, 0.0, 3.4, 0.0, 0, "LDG GEAR"},
            {Surface::kLeftAux, Kind::kText, -46.0, 228.0, 0.0, 3.4, 0.0, 0, "DN"},
            {Surface::kLeftAux, Kind::kText, -34.0, 178.0, 0.0, 2.8, 0.0, 0, "ALT GEAR"},
            {Surface::kLeftAux, Kind::kText, -34.0, 173.0, 0.0, 2.8, 0.0, 0, "EXTENSION"},
            {Surface::kLeftAux, Kind::kGuarded, -34.0, 155.0, 17.0, 26.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -34.0, 104.0, 0.0, 2.8, 0.0, 0, "LIGHTS"},
            {Surface::kLeftAux, Kind::kText, -34.0, 98.0, 0.0, 2.8, 0.0, 0, "LANDING"},
            {Surface::kLeftAux, Kind::kToggle, -34.0, 84.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -50.0, 84.0, 0.0, 2.8, 0.0, 0, "OFF"},
            {Surface::kLeftAux, Kind::kText, -34.0, 69.0, 0.0, 2.8, 0.0, 0, "TAXI"},
            // Outer strip: what falls off, and the parking brake.
            {Surface::kLeftAux, Kind::kPlate, -99.0, 137.0, 62.0, 226.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kText, -99.0, 238.0, 0.0, 3.0, 0.0, 0, "JETTISON"},
            {Surface::kLeftAux, Kind::kText, -99.0, 230.0, 0.0, 2.8, 0.0, 0, "EXT"},
            {Surface::kLeftAux, Kind::kText, -120.0, 226.0, 0.0, 2.8, 0.0, 0, "ALL"},
            {Surface::kLeftAux, Kind::kText, -79.0, 226.0, 0.0, 2.8, 0.0, 0, "SEL"},
            {Surface::kLeftAux, Kind::kHazard, -99.0, 199.0, 50.0, 44.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kKnob, -99.0, 199.0, 30.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftAux, Kind::kText, -99.0, 163.0, 0.0, 2.6, 0.0, 0, "REMAINING"},
            {Surface::kLeftAux, Kind::kText, -99.0, 158.0, 0.0, 2.6, 0.0, 0, "BRK APPL"},
            {Surface::kLeftAux, Kind::kCounter, -99.0, 146.0, 24.0, 12.0, 0.0, 0x40F060, "30"},
            {Surface::kLeftAux, Kind::kText, -99.0, 107.0, 0.0, 2.8, 0.0, 0, "PARKING"},
            {Surface::kLeftAux, Kind::kText, -99.0, 102.0, 0.0, 2.8, 0.0, 0, "BRAKE"},
            {Surface::kLeftAux, Kind::kToggle, -99.0, 85.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -99.0, 69.0, 0.0, 2.8, 0.0, 0, "OFF"},
            // Right of the display.
            {Surface::kRightAux, Kind::kPlate, 34.0, 230.0, 56.0, 424.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kText, 34.0, 292.0, 0.0, 3.2, 0.0, 0, "AUTO RECOVERY"},
            {Surface::kRightAux, Kind::kHazard, 34.0, 262.0, 52.0, 46.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kGuarded, 34.0, 262.0, 18.0, 36.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kPlate, 99.0, 137.0, 62.0, 226.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kText, 99.0, 236.0, 0.0, 2.8, 0.0, 0, "AIRCRAFT ZERO"},
            {Surface::kRightAux, Kind::kText, 99.0, 222.0, 0.0, 2.8, 0.0, 0, "NORM"},
            {Surface::kRightAux, Kind::kText, 78.5, 216.0, 0.0, 2.6, 0.0, 0, "BYPASS"},
            {Surface::kRightAux, Kind::kText, 120.0, 216.0, 0.0, 2.6, 0.0, 0, "ZERO"},
            {Surface::kRightAux, Kind::kKnob, 99.0, 198.0, 27.0, 0.0, 0.0, kPaleKnob, ""},
            // Left console: trim in front of the rail, and behind the throttle what starts the engine.
            {Surface::kLeftConsole, Kind::kPlate, -25.0, -92.0, 42.0, 136.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -25.0, -42.0, 0.0, 3.0, 0.0, 0, "RUDDER"},
            {Surface::kLeftConsole, Kind::kText, -37.0, -60.0, 0.0, 3.0, 0.0, 0, "L"},
            {Surface::kLeftConsole, Kind::kText, -13.0, -60.0, 0.0, 3.0, 0.0, 0, "R"},
            {Surface::kLeftConsole, Kind::kThumbwheel, -25.0, -60.0, 11.0, 16.0, 90.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -25.0, -92.0, 0.0, 3.0, 0.0, 0, "FCS/ENG"},
            {Surface::kLeftConsole, Kind::kText, -25.0, -98.0, 0.0, 3.0, 0.0, 0, "RESET"},
            {Surface::kLeftConsole, Kind::kButton, -25.0, -112.0, 10.0, 0.0, 0.0, 0xD8D8D0, ""},
            {Surface::kLeftConsole, Kind::kPlate, -246.0, -310.0, 54.0, 92.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -246.0, -272.0, 0.0, 3.0, 0.0, 0, "ENGINE"},
            {Surface::kLeftConsole, Kind::kText, -246.0, -278.0, 0.0, 2.8, 0.0, 0, "NORM"},
            {Surface::kLeftConsole, Kind::kGuarded, -246.0, -298.0, 15.0, 26.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -246.0, -318.0, 0.0, 2.8, 0.0, 0, "MOTOR"},
            {Surface::kLeftConsole, Kind::kText, -246.0, -328.0, 0.0, 2.8, 0.0, 0, "VS BIT"},
            {Surface::kLeftConsole, Kind::kButton, -246.0, -339.0, 9.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kLeftConsole, Kind::kPlate, -131.0, -378.0, 162.0, 64.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kKnob, -180.0, -374.0, 18.0, 30.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -180.0, -393.0, 0.0, 3.0, 0.0, 0, "FRICTION"},
            {Surface::kLeftConsole, Kind::kGuarded, -112.0, -374.0, 20.0, 34.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -112.0, -397.0, 0.0, 3.0, 0.0, 0, "THROTTLE ACTIVE"},
            {Surface::kLeftConsole, Kind::kPlate, -170.0, -505.0, 214.0, 172.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kPlate, -208.0, -505.0, 1.6, 150.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -240.0, -437.0, 0.0, 3.0, 0.0, 0, "IPP"},
            {Surface::kLeftConsole, Kind::kToggle, -240.0, -450.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -240.0, -464.0, 0.0, 2.8, 0.0, 0, "OFF/RESET"},
            {Surface::kLeftConsole, Kind::kText, -240.0, -485.0, 0.0, 3.0, 0.0, 0, "ICC1"},
            {Surface::kLeftConsole, Kind::kToggle, -240.0, -498.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -240.0, -512.0, 0.0, 2.8, 0.0, 0, "OFF/RESET"},
            {Surface::kLeftConsole, Kind::kText, -240.0, -533.0, 0.0, 3.0, 0.0, 0, "ICC2"},
            {Surface::kLeftConsole, Kind::kToggle, -240.0, -546.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -240.0, -560.0, 0.0, 2.8, 0.0, 0, "OFF/RESET"},
            {Surface::kLeftConsole, Kind::kText, -165.0, -428.0, 0.0, 3.0, 0.0, 0, "CABIN PRESSURE"},
            {Surface::kLeftConsole, Kind::kText, -165.0, -436.0, 0.0, 2.8, 0.0, 0, "NORM"},
            {Surface::kLeftConsole, Kind::kText, -189.0, -444.0, 0.0, 2.8, 0.0, 0, "DUMP"},
            {Surface::kLeftConsole, Kind::kText, -142.0, -444.0, 0.0, 2.8, 0.0, 0, "ALTN"},
            {Surface::kLeftConsole, Kind::kKnob, -165.0, -457.0, 24.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -98.0, -438.0, 0.0, 3.0, 0.0, 0, "IPP EMER OFF"},
            {Surface::kLeftConsole, Kind::kGuarded, -98.0, -459.0, 22.0, 30.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -165.0, -518.0, 0.0, 3.0, 0.0, 0, "BATT"},
            {Surface::kLeftConsole, Kind::kToggle, -165.0, -532.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -165.0, -548.0, 0.0, 2.8, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kText, -98.0, -504.0, 0.0, 3.0, 0.0, 0, "ENGINE"},
            {Surface::kLeftConsole, Kind::kText, -98.0, -511.0, 0.0, 2.8, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kText, -119.0, -520.0, 0.0, 2.8, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kText, -76.0, -520.0, 0.0, 2.8, 0.0, 0, "START"},
            {Surface::kLeftConsole, Kind::kKnob, -98.0, -533.0, 26.0, 0.0, 0.0, kPaleKnob, ""},
            // Right console: behind the stick.
            {Surface::kRightConsole, Kind::kPlate, 190.0, -258.0, 48.0, 54.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kGuarded, 190.0, -252.0, 17.0, 30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 190.0, -275.0, 0.0, 2.8, 0.0, 0, "STICK ACTIVE"},
        });
        for (const CockpitItem& item : others) {
            made.items.push_back(item);
        }
        return made;
    }();
    return all;
}

core::MeshData structure() {
    SolidBuilder solid;
    add_f35_structure(solid);
    for (const CockpitItem& item : all_items().items) {
        add_static_item(solid, f35_surface(item.surface), item);
    }
    // The slot of the gear handle.
    solid.set_frame(f35_gear_hinge());
    solid.box({-0.0062, -0.036, 0.0142}, {0.0062, 0.036, 0.0152}, kBlack);
    return moved(solid.take(), kToF35);
}

core::MeshData canopy() {
    SolidBuilder solid;
    add_f35_canopy(solid);
    return moved(solid.take(), kToF35);
}

core::MeshData part(CockpitPart part) {
    return moved(f35_part(part), kToF35);
}

PartPose pose(CockpitPart part, const CockpitReadings& readings, double local_time_h) {
    return moved(f35_part_pose(part, readings, local_time_h), kToF35);
}

// The lights of the landing gear are on the display: they are three squares in the strip along its top.
constexpr std::array kParts{CockpitPart::kStick,           CockpitPart::kThrottle,  CockpitPart::kGearHandle,
                            CockpitPart::kGearHandleLight, CockpitPart::kPedalLeft, CockpitPart::kPedalRight};

constexpr std::array<int, kDisplays.size()> kFirstPages = [] {
    std::array<int, kDisplays.size()> pages{};
    for (std::size_t i = 0; i < pages.size(); ++i) {
        pages[i] = static_cast<int>(kDisplays[i].first_page);
    }
    return pages;
}();

} // namespace

const CockpitDesign& f35a_cockpit() {
    static const CockpitDesign design = [] {
        return CockpitDesign{
            .eye_body_m = kEyeBodyM,
            .hud = helmet_glass(kEyeBodyM),
            .has_helmet_display = true,
            .items = all_items().items,
            .body_from_surface = f35_body_from_surface,
            .body_from_gear_hinge = kToF35 * f35_gear_hinge(),
            .parts = kParts,
            .structure = structure,
            .canopy = canopy,
            .part = part,
            .part_pose = pose,
            .display_faces = [] { return glass_faces(kDisplays, kSheetPx, f35_body_from_surface); },
            .displays =
                [](const CockpitReadings& readings, double local_time_h, std::span<const int> pages) {
                    return glass_pictures(kDisplays, kSheetPx, 1, readings, local_time_h, pages);
                },
            .first_pages = kFirstPages,
            .page_keys = all_items().page_keys,
        };
    }();
    return design;
}

} // namespace circuit::game

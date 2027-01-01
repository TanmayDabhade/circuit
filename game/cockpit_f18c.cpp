#include "game/cockpit_design.h"
#include "game/cockpit_paint.h"
#include "game/cockpit_panels.h"
#include "game/cockpit_pieces.h"
#include "game/glass_displays.h"
#include "game/solid_builder.h"

#include <algorithm>
#include <array>
#include <glm/ext/matrix_transform.hpp>
#include <glm/trigonometric.hpp>
#include <vector>

namespace circuit::game {
namespace {

// What is where follows public descriptions of the cockpit; docs/reference/F18C.md says what is estimated.
// Like that of the F-22A it is built around the eye of the F-16C's pilot, and kToF18 moves it.

constexpr glm::dvec3 kEyeBodyM{0.0, 1.24, -4.80};
const glm::dmat4 kToF18 = glm::translate(glm::dmat4(1.0), kEyeBodyM - kPilotEyeBodyM);

/// The third display hangs between the knees, more upright than in the other cockpits: the stick needs room.
glm::dmat4 surface_place(Surface surface) {
    if (surface == Surface::kPedestal) {
        return glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, 0.930, -3.458)),
                           glm::radians(-14.0), glm::dvec3(1.0, 0.0, 0.0));
    }
    return body_from_surface(surface);
}
glm::dmat4 f18_body_from_surface(Surface surface) {
    return kToF18 * surface_place(surface);
}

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
constexpr std::array<DeckStation, 6> kDeck{{{-3.43, 0.490, 0.640, 0.815},
                                            {-3.75, 0.477, 0.652, 0.812},
                                            {-4.10, 0.449, 0.678, 0.806},
                                            {-4.42, 0.420, 0.699, 0.800},
                                            {-4.75, 0.335, 0.738, 0.790},
                                            {-4.95, 0.203, 0.766, 0.784}}};

constexpr double kInchMm = 25.4;
constexpr glm::dvec2 kScreenMm{5 * kInchMm, 5 * kInchMm};
constexpr glm::uvec2 kSheetPx{640, 640};
constexpr std::array<GlassDisplay, 5> kDisplays{{
    // Two digital display indicators and the colour display between the knees, 5 by 5 inches.
    {Surface::kMain, {-162.0, -156.0}, kScreenMm, {0, 0}, {320, 320}, GlassPage::kStores, true},
    {Surface::kMain, {162.0, -156.0}, kScreenMm, {320, 0}, {320, 320}, GlassPage::kAttitude, true},
    {Surface::kPedestal, {0.0, -112.0}, kScreenMm, {0, 320}, {320, 320}, GlassPage::kSituation, true},
    // Engine and fuel digits, and the round standby instruments.
    {Surface::kMain, {-158.0, -292.0}, {126.0, 78.0}, {320, 320}, {260, 161}, GlassPage::kEngineFuel, false},
    {Surface::kMain, {158.0, -292.0}, {156.0, 52.0}, {320, 490}, {318, 106}, GlassPage::kStandby, false},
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
        constexpr std::uint32_t kGreenLamp = 0x30C050;
        const std::array others = std::to_array<CockpitItem>({
            // Up-front control: a scratch pad, five options with their windows, and the keypad.
            {Surface::kIcp, Kind::kPlate, 0.0, -70.0, 128.0, 122.0, 0.0, 1, ""},
            {Surface::kIcp, Kind::kWindow, -14.0, -20.0, 78.0, 13.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, -37.0, -39.0, 13.0, 12.0, 0.0, 0, "1"},
            {Surface::kIcp, Kind::kLegendKey, -18.5, -39.0, 13.0, 12.0, 0.0, 0, "2"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -39.0, 13.0, 12.0, 0.0, 0, "3"},
            {Surface::kIcp, Kind::kLegendKey, -37.0, -55.5, 13.0, 12.0, 0.0, 0, "4"},
            {Surface::kIcp, Kind::kLegendKey, -18.5, -55.5, 13.0, 12.0, 0.0, 0, "5"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -55.5, 13.0, 12.0, 0.0, 0, "6"},
            {Surface::kIcp, Kind::kLegendKey, -37.0, -72.0, 13.0, 12.0, 0.0, 0, "7"},
            {Surface::kIcp, Kind::kLegendKey, -18.5, -72.0, 13.0, 12.0, 0.0, 0, "8"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -72.0, 13.0, 12.0, 0.0, 0, "9"},
            {Surface::kIcp, Kind::kLegendKey, -37.0, -88.5, 13.0, 12.0, 0.0, 0, "CLR"},
            {Surface::kIcp, Kind::kLegendKey, -18.5, -88.5, 13.0, 12.0, 0.0, 0, "0"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -88.5, 13.0, 12.0, 0.0, 0, "ENT"},
            {Surface::kIcp, Kind::kWindow, 38.0, -24.0, 30.0, 10.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, 16.5, -24.0, 7.5, 7.5, 0.0, 0, ""},
            {Surface::kIcp, Kind::kWindow, 38.0, -39.5, 30.0, 10.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, 16.5, -39.5, 7.5, 7.5, 0.0, 0, ""},
            {Surface::kIcp, Kind::kWindow, 38.0, -55.0, 30.0, 10.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, 16.5, -55.0, 7.5, 7.5, 0.0, 0, ""},
            {Surface::kIcp, Kind::kWindow, 38.0, -70.5, 30.0, 10.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, 16.5, -70.5, 7.5, 7.5, 0.0, 0, ""},
            {Surface::kIcp, Kind::kWindow, 38.0, -86.0, 30.0, 10.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, 16.5, -86.0, 7.5, 7.5, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, -51.0, -107.0, 13.0, 8.5, 0.0, 0, "A/P"},
            {Surface::kIcp, Kind::kLegendKey, -34.0, -107.0, 13.0, 8.5, 0.0, 0, "IFF"},
            {Surface::kIcp, Kind::kLegendKey, -17.0, -107.0, 13.0, 8.5, 0.0, 0, "TCN"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -107.0, 13.0, 8.5, 0.0, 0, "ILS"},
            {Surface::kIcp, Kind::kLegendKey, 17.0, -107.0, 13.0, 8.5, 0.0, 0, "D/L"},
            {Surface::kIcp, Kind::kLegendKey, 34.0, -107.0, 13.0, 8.5, 0.0, 0, "BCN"},
            {Surface::kIcp, Kind::kLegendKey, 51.0, -107.0, 13.0, 8.5, 0.0, 0, "ON"},
            {Surface::kIcp, Kind::kKnob, -52.0, -122.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kKnob, 52.0, -122.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, -36.0, -122.0, 0.0, 2.8, 0.0, 0, "COM 1"},
            {Surface::kIcp, Kind::kText, 36.0, -122.0, 0.0, 2.8, 0.0, 0, "COM 2"},
            {Surface::kIcp, Kind::kButton, -54.0, -46.0, 9.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kIcp, Kind::kText, -54.0, -54.0, 0.0, 2.4, 0.0, 0, "I/P"},
            {Surface::kIcp, Kind::kKnob, -54.0, -72.0, 12.0, 30.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, -54.0, -83.0, 0.0, 2.4, 0.0, 0, "ADF"},
            // Below it the head-up display and its symbols.
            {Surface::kMain, Kind::kPlate, 0.0, -168.0, 124.0, 54.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kText, 0.0, -147.0, 0.0, 3.0, 0.0, 0, "HUD"},
            {Surface::kMain, Kind::kKnob, -44.0, -164.0, 15.0, 0.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, -44.0, -179.0, 0.0, 2.4, 0.0, 0, "REJECT"},
            {Surface::kMain, Kind::kKnob, -15.0, -164.0, 15.0, 60.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, -15.0, -179.0, 0.0, 2.4, 0.0, 0, "BRT"},
            {Surface::kMain, Kind::kKnob, 15.0, -164.0, 15.0, 0.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, 15.0, -179.0, 0.0, 2.4, 0.0, 0, "BLACK LVL"},
            {Surface::kMain, Kind::kKnob, 44.0, -164.0, 15.0, 0.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, 44.0, -179.0, 0.0, 2.4, 0.0, 0, "BALANCE"},
            // Warning lights over the displays.
            {Surface::kMain, Kind::kLamp, -196.0, -52.0, 32.0, 13.0, 0.0, kRedLamp, "FIRE L"},
            {Surface::kMain, Kind::kLamp, -160.0, -52.0, 32.0, 13.0, 0.0, kAmberLamp, "MASTER|CAUTION"},
            {Surface::kMain, Kind::kLamp, -124.0, -52.0, 26.0, 13.0, 0.0, kGreenLamp, "GO"},
            {Surface::kMain, Kind::kLamp, -94.0, -52.0, 26.0, 13.0, 0.0, kAmberLamp, "NO GO"},
            {Surface::kMain, Kind::kLamp, 94.0, -52.0, 26.0, 13.0, 0.0, kRedLamp, "SAM"},
            {Surface::kMain, Kind::kLamp, 124.0, -52.0, 26.0, 13.0, 0.0, kRedLamp, "AI"},
            {Surface::kMain, Kind::kLamp, 160.0, -52.0, 32.0, 13.0, 0.0, kRedLamp, "AAA"},
            {Surface::kMain, Kind::kLamp, 196.0, -52.0, 32.0, 13.0, 0.0, kRedLamp, "FIRE R"},
            // Left of the left display: what the weapons are for. Right of the right one: what defends.
            {Surface::kMain, Kind::kPlate, -277.0, -190.0, 58.0, 132.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kLegendKey, -288.0, -146.0, 17.0, 15.0, 0.0, 0, "A/A"},
            {Surface::kMain, Kind::kLegendKey, -265.0, -146.0, 17.0, 15.0, 0.0, 0, "A/G"},
            {Surface::kMain, Kind::kToggle, -277.0, -182.0, 13.0, -1.0, 0.0, 0, "", true},
            {Surface::kMain, Kind::kText, -277.0, -198.0, 0.0, 3.0, 0.0, 0, "SAFE"},
            {Surface::kMain, Kind::kText, -277.0, -166.0, 0.0, 3.0, 0.0, 0, "ARM"},
            {Surface::kMain, Kind::kText, -277.0, -207.0, 0.0, 2.8, 0.0, 0, "MASTER ARM"},
            {Surface::kMain, Kind::kButton, -277.0, -228.0, 17.0, 0.0, 0.0, 0xC82020, ""},
            {Surface::kMain, Kind::kText, -277.0, -243.0, 0.0, 2.8, 0.0, 0, "EMERG JETT"},
            {Surface::kMain, Kind::kPlate, 277.0, -190.0, 58.0, 132.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kKnob, 277.0, -148.0, 20.0, -60.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, 277.0, -166.0, 0.0, 3.0, 0.0, 0, "ECM"},
            {Surface::kMain, Kind::kToggle, 277.0, -190.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, 277.0, -206.0, 0.0, 3.0, 0.0, 0, "DISPENSER"},
            {Surface::kMain, Kind::kButton, 277.0, -228.0, 15.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kMain, Kind::kText, 277.0, -243.0, 0.0, 2.8, 0.0, 0, "JETT SEL"},
            // Beside the pilot's left knee: landing gear, flaps and brakes.
            {Surface::kLeftAux, Kind::kPlate, -62.0, 262.0, 112.0, 118.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kText, -60.0, 313.0, 0.0, 3.4, 0.0, 0, "LANDING GEAR"},
            {Surface::kLeftAux, Kind::kText, -98.0, 254.0, 0.0, 2.8, 0.0, 0, "NOSE L R"},
            {Surface::kLeftAux, Kind::kKnob, -96.0, 226.0, 18.0, -40.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -96.0, 210.0, 0.0, 2.8, 0.0, 0, "SEL JETT"},
            {Surface::kLeftAux, Kind::kPlate, -62.0, 130.0, 112.0, 116.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kToggle, -95.0, 156.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -95.0, 140.0, 0.0, 3.0, 0.0, 0, "FLAP"},
            {Surface::kLeftAux, Kind::kText, -95.0, 172.0, 0.0, 3.0, 0.0, 0, "AUTO"},
            {Surface::kLeftAux, Kind::kToggle, -62.0, 156.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -62.0, 140.0, 0.0, 3.0, 0.0, 0, "LDG LIGHT"},
            {Surface::kLeftAux, Kind::kToggle, -29.0, 156.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -29.0, 140.0, 0.0, 3.0, 0.0, 0, "ANTI SKID"},
            {Surface::kLeftAux, Kind::kToggle, -95.0, 110.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -95.0, 94.0, 0.0, 3.0, 0.0, 0, "LAUNCH BAR"},
            {Surface::kLeftAux, Kind::kToggle, -62.0, 110.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -62.0, 94.0, 0.0, 3.0, 0.0, 0, "HOOK BYP"},
            {Surface::kLeftAux, Kind::kLever, -26.0, 104.0, 18.0, 34.0, 0.0, 0xE0A010, ""},
            {Surface::kLeftAux, Kind::kText, -26.0, 80.0, 0.0, 2.8, 0.0, 0, "PARK BRK"},
            // Right knee: arresting hook, wing fold, and lights for faults.
            {Surface::kRightAux, Kind::kPlate, 62.0, 262.0, 112.0, 118.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kText, 62.0, 313.0, 0.0, 3.4, 0.0, 0, "CAUTION"},
            {Surface::kRightAux, Kind::kLamp, 26.0, 296.0, 32.0, 12.0, 0.0, kAmberLamp, "CK SEAT"},
            {Surface::kRightAux, Kind::kLamp, 62.0, 296.0, 32.0, 12.0, 0.0, kAmberLamp, "APU ACC"},
            {Surface::kRightAux, Kind::kLamp, 98.0, 296.0, 32.0, 12.0, 0.0, kAmberLamp, "BATT SW"},
            {Surface::kRightAux, Kind::kLamp, 26.0, 281.0, 32.0, 12.0, 0.0, kAmberLamp, "FCS HOT"},
            {Surface::kRightAux, Kind::kLamp, 62.0, 281.0, 32.0, 12.0, 0.0, kAmberLamp, "GEN TIE"},
            {Surface::kRightAux, Kind::kLamp, 98.0, 281.0, 32.0, 12.0, 0.0, kAmberLamp, "SPARE"},
            {Surface::kRightAux, Kind::kLamp, 26.0, 266.0, 32.0, 12.0, 0.0, kAmberLamp, "FUEL LO"},
            {Surface::kRightAux, Kind::kLamp, 62.0, 266.0, 32.0, 12.0, 0.0, kAmberLamp, "FCES"},
            {Surface::kRightAux, Kind::kLamp, 98.0, 266.0, 32.0, 12.0, 0.0, kAmberLamp, "L GEN"},
            {Surface::kRightAux, Kind::kLamp, 26.0, 251.0, 32.0, 12.0, 0.0, kAmberLamp, "R GEN"},
            {Surface::kRightAux, Kind::kLamp, 62.0, 251.0, 32.0, 12.0, 0.0, kAmberLamp, "OIL"},
            {Surface::kRightAux, Kind::kLamp, 98.0, 251.0, 32.0, 12.0, 0.0, kAmberLamp, "SPARE"},
            {Surface::kRightAux, Kind::kText, 62.0, 226.0, 0.0, 2.8, 0.0, 0, "CABIN ALT"},
            {Surface::kRightAux, Kind::kCounter, 62.0, 214.0, 40.0, 12.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kPlate, 62.0, 130.0, 112.0, 116.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kLever, 32.0, 150.0, 16.0, 44.0, 0.0, 0x30343A, ""},
            {Surface::kRightAux, Kind::kText, 32.0, 120.0, 0.0, 3.0, 0.0, 0, "HOOK"},
            {Surface::kRightAux, Kind::kLever, 88.0, 150.0, 16.0, 44.0, 0.0, 0xE0A010, ""},
            {Surface::kRightAux, Kind::kText, 88.0, 120.0, 0.0, 3.0, 0.0, 0, "WING FOLD"},
            {Surface::kRightAux, Kind::kToggle, 62.0, 100.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 62.0, 84.0, 0.0, 3.0, 0.0, 0, "AV COOL"},
            // Left console, from front to back.
            {Surface::kLeftConsole, Kind::kPlate, -70.0, -65.0, 118.0, 110.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -70.0, -17.0, 0.0, 3.4, 0.0, 0, "FLIGHT CONTROLS"},
            {Surface::kLeftConsole, Kind::kKnob, -40.0, -45.0, 20.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -40.0, -63.0, 0.0, 3.0, 0.0, 0, "RUD TRIM"},
            {Surface::kLeftConsole, Kind::kButton, -95.0, -45.0, 13.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kLeftConsole, Kind::kText, -95.0, -60.0, 0.0, 3.0, 0.0, 0, "T/O TRIM"},
            {Surface::kLeftConsole, Kind::kButton, -40.0, -90.0, 13.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kLeftConsole, Kind::kText, -40.0, -104.0, 0.0, 3.0, 0.0, 0, "RESET"},
            {Surface::kLeftConsole, Kind::kToggle, -95.0, -90.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -95.0, -106.0, 0.0, 3.0, 0.0, 0, "GAIN"},
            {Surface::kLeftConsole, Kind::kPlate, -195.0, -65.0, 104.0, 110.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -195.0, -17.0, 0.0, 3.4, 0.0, 0, "EXTERIOR LIGHTS"},
            {Surface::kLeftConsole, Kind::kKnob, -222.0, -45.0, 20.0, 60.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -222.0, -63.0, 0.0, 3.0, 0.0, 0, "POSITION"},
            {Surface::kLeftConsole, Kind::kKnob, -168.0, -45.0, 20.0, 30.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -168.0, -63.0, 0.0, 3.0, 0.0, 0, "FORM"},
            {Surface::kLeftConsole, Kind::kToggle, -222.0, -90.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -222.0, -106.0, 0.0, 3.0, 0.0, 0, "STROBE"},
            {Surface::kLeftConsole, Kind::kToggle, -168.0, -90.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -168.0, -106.0, 0.0, 3.0, 0.0, 0, "PROBE"},
            {Surface::kLeftConsole, Kind::kPlate, -140.0, -450.0, 250.0, 130.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -140.0, -394.0, 0.0, 3.4, 0.0, 0, "FUEL"},
            {Surface::kLeftConsole, Kind::kToggle, -40.0, -425.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -40.0, -441.0, 0.0, 3.0, 0.0, 0, "CRANK L"},
            {Surface::kLeftConsole, Kind::kToggle, -80.0, -425.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -80.0, -441.0, 0.0, 3.0, 0.0, 0, "CRANK R"},
            {Surface::kLeftConsole, Kind::kToggle, -120.0, -425.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -120.0, -441.0, 0.0, 3.0, 0.0, 0, "APU"},
            {Surface::kLeftConsole, Kind::kToggle, -165.0, -425.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -165.0, -441.0, 0.0, 3.0, 0.0, 0, "EXT TANKS"},
            {Surface::kLeftConsole, Kind::kToggle, -210.0, -425.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -210.0, -441.0, 0.0, 3.0, 0.0, 0, "CTR TANK"},
            {Surface::kLeftConsole, Kind::kToggle, -245.0, -425.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -245.0, -441.0, 0.0, 3.0, 0.0, 0, "DUMP"},
            {Surface::kLeftConsole, Kind::kKnob, -50.0, -475.0, 22.0, 60.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -50.0, -494.0, 0.0, 3.0, 0.0, 0, "OXYGEN"},
            {Surface::kLeftConsole, Kind::kKnob, -105.0, -475.0, 18.0, 20.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -105.0, -492.0, 0.0, 3.0, 0.0, 0, "VOL ICS"},
            {Surface::kLeftConsole, Kind::kKnob, -155.0, -475.0, 18.0, 40.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -155.0, -492.0, 0.0, 3.0, 0.0, 0, "VOL RWR"},
            {Surface::kLeftConsole, Kind::kToggle, -210.0, -475.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -210.0, -491.0, 0.0, 3.0, 0.0, 0, "COMM ANT"},
            // Right console.
            {Surface::kRightConsole, Kind::kPlate, 70.0, -65.0, 118.0, 110.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 70.0, -17.0, 0.0, 3.4, 0.0, 0, "ELECTRICAL"},
            {Surface::kRightConsole, Kind::kToggle, 30.0, -50.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 30.0, -66.0, 0.0, 3.0, 0.0, 0, "L GEN"},
            {Surface::kRightConsole, Kind::kToggle, 70.0, -50.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 70.0, -66.0, 0.0, 3.0, 0.0, 0, "BATT"},
            {Surface::kRightConsole, Kind::kToggle, 110.0, -50.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 110.0, -66.0, 0.0, 3.0, 0.0, 0, "R GEN"},
            {Surface::kRightConsole, Kind::kRoundLamp, 50.0, -95.0, 10.0, 0.0, 0.0, kAmberLamp, ""},
            {Surface::kRightConsole, Kind::kRoundLamp, 90.0, -95.0, 10.0, 0.0, 0.0, kAmberLamp, ""},
            {Surface::kRightConsole, Kind::kPlate, 195.0, -65.0, 104.0, 110.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 195.0, -17.0, 0.0, 3.4, 0.0, 0, "AIR"},
            {Surface::kRightConsole, Kind::kKnob, 168.0, -45.0, 20.0, 30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 168.0, -63.0, 0.0, 3.0, 0.0, 0, "CABIN"},
            {Surface::kRightConsole, Kind::kKnob, 222.0, -45.0, 20.0, -30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 222.0, -63.0, 0.0, 3.0, 0.0, 0, "SUIT"},
            {Surface::kRightConsole, Kind::kToggle, 168.0, -90.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 168.0, -106.0, 0.0, 3.0, 0.0, 0, "PITOT"},
            {Surface::kRightConsole, Kind::kKnob, 222.0, -88.0, 18.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 222.0, -105.0, 0.0, 3.0, 0.0, 0, "BLEED"},
            {Surface::kRightConsole, Kind::kPlate, 130.0, -190.0, 234.0, 110.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 130.0, -142.0, 0.0, 3.4, 0.0, 0, "INTERIOR LIGHTS"},
            {Surface::kRightConsole, Kind::kKnob, 35.0, -170.0, 18.0, 60.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 35.0, -187.0, 0.0, 3.0, 0.0, 0, "CONSOLES"},
            {Surface::kRightConsole, Kind::kKnob, 80.0, -170.0, 18.0, 60.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 80.0, -187.0, 0.0, 3.0, 0.0, 0, "INST PNL"},
            {Surface::kRightConsole, Kind::kKnob, 125.0, -170.0, 18.0, 40.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 125.0, -187.0, 0.0, 3.0, 0.0, 0, "FLOOD"},
            {Surface::kRightConsole, Kind::kKnob, 170.0, -170.0, 18.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 170.0, -187.0, 0.0, 3.0, 0.0, 0, "CHART"},
            {Surface::kRightConsole, Kind::kKnob, 215.0, -170.0, 18.0, 80.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 215.0, -187.0, 0.0, 3.0, 0.0, 0, "WARN"},
            {Surface::kRightConsole, Kind::kToggle, 35.0, -216.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 35.0, -232.0, 0.0, 3.0, 0.0, 0, "MODE"},
            {Surface::kRightConsole, Kind::kToggle, 80.0, -216.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 80.0, -232.0, 0.0, 3.0, 0.0, 0, "LT TEST"},
            {Surface::kRightConsole, Kind::kCard, 170.0, -216.0, 110.0, 30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kPlate, 130.0, -330.0, 234.0, 120.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 130.0, -277.0, 0.0, 3.4, 0.0, 0, "SENSORS"},
            {Surface::kRightConsole, Kind::kToggle, 35.0, -310.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 35.0, -326.0, 0.0, 3.0, 0.0, 0, "FLIR"},
            {Surface::kRightConsole, Kind::kToggle, 80.0, -310.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 80.0, -326.0, 0.0, 3.0, 0.0, 0, "LTD/R"},
            {Surface::kRightConsole, Kind::kToggle, 125.0, -310.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 125.0, -326.0, 0.0, 3.0, 0.0, 0, "LST"},
            {Surface::kRightConsole, Kind::kKnob, 205.0, -312.0, 30.0, 45.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 205.0, -335.0, 0.0, 3.0, 0.0, 0, "INS"},
            {Surface::kRightConsole, Kind::kKnob, 50.0, -358.0, 24.0, 45.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 50.0, -378.0, 0.0, 3.0, 0.0, 0, "RADAR"},
            {Surface::kRightConsole, Kind::kKnob, 120.0, -358.0, 20.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 120.0, -376.0, 0.0, 3.0, 0.0, 0, "DEFOG"},
            {Surface::kRightConsole, Kind::kPlate, 140.0, -640.0, 250.0, 160.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 140.0, -570.0, 0.0, 3.4, 0.0, 0, "KY-58"},
            {Surface::kRightConsole, Kind::kKnob, 80.0, -610.0, 22.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 80.0, -629.0, 0.0, 3.0, 0.0, 0, "MODE"},
            {Surface::kRightConsole, Kind::kKnob, 140.0, -610.0, 22.0, 30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 140.0, -629.0, 0.0, 3.0, 0.0, 0, "FILL"},
            {Surface::kRightConsole, Kind::kKnob, 200.0, -610.0, 22.0, 50.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 200.0, -629.0, 0.0, 3.0, 0.0, 0, "VOL"},
        });
        made.items.insert(made.items.end(), others.begin(), others.end());
        return made;
    }();
    return all;
}

glm::dvec2 mm(double x, double y) {
    return glm::dvec2(x, y) * 0.001;
}

void add_panel(SolidBuilder& solid) {
    solid.set_frame(body_from_surface(Surface::kMain));
    solid.plate({mm(-318, -352), mm(-76, -352), mm(-76, -200), mm(76, -200), mm(76, -352), mm(318, -352),
                 mm(318, -108), mm(236, -4), mm(-236, -4), mm(-318, -108)},
                -0.012, 0.0, kPanelGray);
    add_glareshield(solid,
                    {mm(-330, -300), mm(-328, -104), mm(-240, 4), mm(240, 4), mm(328, -104), mm(330, -300)});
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
    // Under the up-front control, and the projector of the head-up display.
    solid.set_frame(body_from_surface(Surface::kIcp));
    solid.box({-0.065, -0.132, -0.07}, {0.065, -0.008, -0.0005}, kBlack);
    solid.box({-0.100, -0.030, -0.20}, {0.100, 0.024, -0.02}, kGlareshield);
    // Behind the display between the knees, and its foot.
    solid.set_frame(surface_place(Surface::kPedestal));
    solid.box({-0.080, -0.192, -0.06}, {0.080, -0.030, -0.0005}, kPanelGray);
    solid.set_frame(glm::dmat4(1.0));
    solid.skin({ring({0.0, 0.76, -3.50}, {0.075, 0.0, 0.0}, {0.0, 0.0, 0.040}, 8.0),
                ring({0.0, kCockpitFloorM, -3.54}, {0.085, 0.0, 0.0}, {0.0, 0.0, 0.06}, 8.0)},
               kPanelGray);
}

constexpr glm::dvec3 kStickPivotM{0.0, 0.265, -3.31};
constexpr glm::dvec3 kGripM{0.0, 0.560, -3.245};
/// The grip is that of the F-16C, which comes from the F-4 as this one does, but upright and in the middle.
const glm::dmat4 kGripPlace = glm::translate(glm::dmat4(1.0), kGripM) *
                              glm::rotate(glm::dmat4(1.0), glm::radians(12.0), glm::dvec3(0.0, 1.0, 0.0)) *
                              glm::translate(glm::dmat4(1.0), glm::dvec3(-0.2965, -0.545, 3.205));

core::MeshData structure() {
    SolidBuilder solid;
    add_tub(solid, kStations);
    add_console_bodies(solid);
    add_panel(solid);
    add_deck(solid, kDeck);
    HudGlass glass = f18c_cockpit().hud;
    glass.center -= kEyeBodyM - kPilotEyeBodyM;
    add_combiner(solid, glass);
    add_seat(solid);
    add_pedal_rails(solid);
    add_throttle_rail(solid);
    // The boot that the stick stands in.
    solid.set_frame(glm::dmat4(1.0));
    solid.skin({ring({0.0, kCockpitFloorM, -3.31}, {0.070, 0.0, 0.0}, {0.0, 0.0, 0.070}, 4.0),
                ring({0.0, kCockpitFloorM + 0.045, -3.31}, {0.030, 0.0, 0.0}, {0.0, 0.0, 0.030})},
               kRubber);
    darken_depths(solid.mesh());
    for (const CockpitItem& item : all_items().items) {
        add_static_item(solid, surface_place(item.surface), item);
    }
    add_gear_guide(solid);
    return moved(solid.take(), kToF18);
}

core::MeshData part(CockpitPart part) {
    if (part != CockpitPart::kStick) {
        return moved(glass_part(part), kToF18);
    }
    SolidBuilder solid;
    solid.rod({kStickPivotM, kGripM - glm::dvec3(0.0, 0.10, 0.03), kGripM + glm::dvec3(0.0, 0.012, 0.0)},
              0.015, kDarkMetal);
    core::MeshData stick = solid.take();
    const core::MeshData grip = moved(cockpit_part(part), kGripPlace);
    const auto first = static_cast<std::uint32_t>(stick.positions.size());
    stick.positions.insert(stick.positions.end(), grip.positions.begin(), grip.positions.end());
    stick.normals.insert(stick.normals.end(), grip.normals.begin(), grip.normals.end());
    stick.uvs.insert(stick.uvs.end(), grip.uvs.begin(), grip.uvs.end());
    stick.colors.insert(stick.colors.end(), grip.colors.begin(), grip.colors.end());
    for (const std::uint32_t index : grip.indices) {
        stick.indices.push_back(first + index);
    }
    return moved(stick, kToF18);
}

PartPose pose(CockpitPart part, const CockpitReadings& readings, double local_time_h) {
    if (part != CockpitPart::kStick) {
        return moved(glass_part_pose(part, readings, local_time_h), kToF18);
    }
    const auto about = [](double angle_rad, const glm::dvec3& axis) {
        return glm::rotate(glm::translate(glm::dmat4(1.0), kStickPivotM), angle_rad, axis) *
               glm::translate(glm::dmat4(1.0), -kStickPivotM);
    };
    PartPose stick;
    stick.motion = about(readings.hands.pitch * glm::radians(10.0), {1.0, 0.0, 0.0}) *
                   about(-readings.hands.roll * glm::radians(12.0), {0.0, 0.0, 1.0});
    return moved(stick, kToF18);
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

const CockpitDesign& f18c_cockpit() {
    static const CockpitDesign design = [] {
        HudGlass glass = hud_glass();
        glass.center = glm::dvec3(kToF18 * glm::dvec4(0.0, 1.198, -3.42, 1.0));
        return CockpitDesign{
            .eye_body_m = kEyeBodyM,
            .hud = glass,
            .items = all_items().items,
            .body_from_surface = f18_body_from_surface,
            .body_from_gear_hinge = kToF18 * glass_gear_hinge(),
            .parts = kParts,
            .structure = structure,
            .part = part,
            .part_pose = pose,
            .display_faces = [] { return glass_faces(kDisplays, kSheetPx, f18_body_from_surface); },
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

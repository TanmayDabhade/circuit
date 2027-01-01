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

// What is where follows public descriptions of the cockpit; docs/reference/F15E.md says what is estimated.
// Like that of the F-22A it is built around the eye of the F-16C's pilot, and kToF15 moves it.

constexpr glm::dvec3 kEyeBodyM{0.0, 1.50, -5.60};
const glm::dmat4 kToF15 = glm::translate(glm::dmat4(1.0), kEyeBodyM - kPilotEyeBodyM);

/// The standby instruments are between the knees, upright, because the stick needs room.
glm::dmat4 surface_place(Surface surface) {
    if (surface == Surface::kPedestal) {
        return glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, 0.8215, -3.405)),
                           glm::radians(-14.0), glm::dvec3(1.0, 0.0, 0.0));
    }
    return body_from_surface(surface);
}
glm::dmat4 f15_body_from_surface(Surface surface) {
    return kToF15 * surface_place(surface);
}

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

constexpr double kInchMm = 25.4;
constexpr glm::uvec2 kSheetPx{640, 640};
constexpr std::array<GlassDisplay, 5> kDisplays{{
    // Two multi-purpose displays, 6 by 6 inches, and the colour display between them, 5 by 5.
    {Surface::kMain,
     {-170.0, -150.0},
     {6 * kInchMm, 6 * kInchMm},
     {0, 0},
     {320, 320},
     GlassPage::kStores,
     true},
    {Surface::kMain,
     {170.0, -150.0},
     {6 * kInchMm, 6 * kInchMm},
     {320, 0},
     {320, 320},
     GlassPage::kAttitude,
     true},
    {Surface::kMain,
     {0.0, -224.0},
     {5 * kInchMm, 5 * kInchMm},
     {0, 320},
     {320, 320},
     GlassPage::kSituation,
     true},
    // Engine monitor, and the standby instruments between the knees.
    {Surface::kMain, {-166.0, -300.0}, {126.0, 78.0}, {320, 320}, {260, 161}, GlassPage::kEngineFuel, false},
    {Surface::kPedestal, {0.0, -84.0}, {156.0, 52.0}, {320, 490}, {318, 106}, GlassPage::kStandby, false},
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
            // Up-front control: a picture of six lines with keys on both sides, the keypad and both radios.
            {Surface::kIcp, Kind::kPlate, 0.0, -70.0, 140.0, 124.0, 0.0, 1, ""},
            {Surface::kIcp, Kind::kWindow, 0.0, -32.0, 92.0, 44.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, -57.0, -14.5, 9.0, 7.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, 57.0, -14.5, 9.0, 7.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, -57.0, -24.1, 9.0, 7.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, 57.0, -24.1, 9.0, 7.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, -57.0, -33.7, 9.0, 7.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, 57.0, -33.7, 9.0, 7.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, -57.0, -43.3, 9.0, 7.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, 57.0, -43.3, 9.0, 7.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, -57.0, -52.9, 9.0, 7.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, 57.0, -52.9, 9.0, 7.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kLegendKey, -27.0, -65.5, 15.0, 12.5, 0.0, 0, "A 1"},
            {Surface::kIcp, Kind::kLegendKey, -9.0, -65.5, 15.0, 12.5, 0.0, 0, "N 2"},
            {Surface::kIcp, Kind::kLegendKey, 9.0, -65.5, 15.0, 12.5, 0.0, 0, "B 3"},
            {Surface::kIcp, Kind::kLegendKey, 27.0, -65.5, 15.0, 12.5, 0.0, 0, "GREC"},
            {Surface::kIcp, Kind::kLegendKey, -27.0, -81.0, 15.0, 12.5, 0.0, 0, "W 4"},
            {Surface::kIcp, Kind::kLegendKey, -9.0, -81.0, 15.0, 12.5, 0.0, 0, "M 5"},
            {Surface::kIcp, Kind::kLegendKey, 9.0, -81.0, 15.0, 12.5, 0.0, 0, "E 6"},
            {Surface::kIcp, Kind::kLegendKey, 27.0, -81.0, 15.0, 12.5, 0.0, 0, "DATA"},
            {Surface::kIcp, Kind::kLegendKey, -27.0, -96.5, 15.0, 12.5, 0.0, 0, "7"},
            {Surface::kIcp, Kind::kLegendKey, -9.0, -96.5, 15.0, 12.5, 0.0, 0, "S 8"},
            {Surface::kIcp, Kind::kLegendKey, 9.0, -96.5, 15.0, 12.5, 0.0, 0, "C 9"},
            {Surface::kIcp, Kind::kLegendKey, 27.0, -96.5, 15.0, 12.5, 0.0, 0, "MENU"},
            {Surface::kIcp, Kind::kLegendKey, -27.0, -112.0, 15.0, 12.5, 0.0, 0, "SHF"},
            {Surface::kIcp, Kind::kLegendKey, -9.0, -112.0, 15.0, 12.5, 0.0, 0, "- 0"},
            {Surface::kIcp, Kind::kLegendKey, 9.0, -112.0, 15.0, 12.5, 0.0, 0, "CLR"},
            {Surface::kIcp, Kind::kLegendKey, 27.0, -112.0, 15.0, 12.5, 0.0, 0, "EMIS"},
            {Surface::kIcp, Kind::kKnob, -57.0, -72.0, 13.0, 20.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, -57.0, -83.0, 0.0, 2.4, 0.0, 0, "R1 VOL"},
            {Surface::kIcp, Kind::kKnob, 57.0, -72.0, 13.0, -20.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, 57.0, -83.0, 0.0, 2.4, 0.0, 0, "R2 VOL"},
            {Surface::kIcp, Kind::kKnob, -57.0, -96.0, 14.0, 0.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, -57.0, -108.0, 0.0, 2.4, 0.0, 0, "R1 CHAN"},
            {Surface::kIcp, Kind::kKnob, 57.0, -96.0, 14.0, 0.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, 57.0, -108.0, 0.0, 2.4, 0.0, 0, "R2 CHAN"},
            {Surface::kIcp, Kind::kText, -57.0, -124.0, 0.0, 2.4, 0.0, 0, "BRT"},
            {Surface::kIcp, Kind::kButton, -57.0, -116.0, 8.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kIcp, Kind::kButton, 57.0, -116.0, 8.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kIcp, Kind::kText, 57.0, -124.0, 0.0, 2.4, 0.0, 0, "GREC C"},
            // Lights over the displays, weapons on the left, fire on the right, faults below.
            {Surface::kMain, Kind::kLamp, -206.0, -46.0, 32.0, 12.0, 0.0, kRedLamp, "L FIRE"},
            {Surface::kMain, Kind::kLamp, -168.0, -46.0, 32.0, 12.0, 0.0, kAmberLamp, "MASTER|CAUTION"},
            {Surface::kMain, Kind::kLamp, -130.0, -46.0, 28.0, 12.0, 0.0, kRedLamp, "AI"},
            {Surface::kMain, Kind::kLamp, -96.0, -46.0, 28.0, 12.0, 0.0, kRedLamp, "SAM"},
            {Surface::kMain, Kind::kLamp, 96.0, -46.0, 28.0, 12.0, 0.0, kRedLamp, "R FIRE"},
            {Surface::kMain, Kind::kLamp, 130.0, -46.0, 28.0, 12.0, 0.0, kGreenLamp, "LOCK|SHOOT"},
            {Surface::kMain, Kind::kLamp, 168.0, -46.0, 32.0, 12.0, 0.0, kGreenLamp, "LASER|ARMED"},
            {Surface::kMain, Kind::kLamp, 206.0, -46.0, 32.0, 12.0, 0.0, kGreenLamp, "AAI"},
            {Surface::kMain, Kind::kPlate, -290.0, -196.0, 44.0, 126.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kText, -290.0, -140.0, 0.0, 3.4, 0.0, 0, "ARMT"},
            {Surface::kMain, Kind::kToggle, -290.0, -172.0, 13.0, -1.0, 0.0, 0, "", true},
            {Surface::kMain, Kind::kText, -290.0, -156.0, 0.0, 3.0, 0.0, 0, "ARM"},
            {Surface::kMain, Kind::kText, -290.0, -188.0, 0.0, 3.0, 0.0, 0, "SAFE"},
            {Surface::kMain, Kind::kText, -290.0, -197.0, 0.0, 2.6, 0.0, 0, "MASTER ARM"},
            {Surface::kMain, Kind::kButton, -290.0, -222.0, 17.0, 0.0, 0.0, 0xC82020, ""},
            {Surface::kMain, Kind::kText, -290.0, -237.0, 0.0, 2.6, 0.0, 0, "EMERG JETT"},
            {Surface::kMain, Kind::kPlate, 290.0, -196.0, 44.0, 126.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kText, 290.0, -140.0, 0.0, 3.4, 0.0, 0, "FIRE"},
            {Surface::kMain, Kind::kButton, 290.0, -160.0, 13.0, 0.0, 0.0, 0xC82020, ""},
            {Surface::kMain, Kind::kText, 290.0, -172.0, 0.0, 2.6, 0.0, 0, "AMAD"},
            {Surface::kMain, Kind::kButton, 290.0, -188.0, 13.0, 0.0, 0.0, 0xC82020, ""},
            {Surface::kMain, Kind::kText, 290.0, -200.0, 0.0, 2.6, 0.0, 0, "ENG"},
            {Surface::kMain, Kind::kToggle, 290.0, -224.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, 290.0, -240.0, 0.0, 2.6, 0.0, 0, "DISCH"},
            {Surface::kMain, Kind::kPlate, 166.0, -300.0, 128.0, 88.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kText, 166.0, -263.0, 0.0, 3.4, 0.0, 0, "CAUTION"},
            {Surface::kMain, Kind::kLamp, 125.0, -279.0, 38.0, 12.0, 0.0, kAmberLamp, "ENGINE"},
            {Surface::kMain, Kind::kLamp, 166.0, -279.0, 38.0, 12.0, 0.0, kAmberLamp, "HYD"},
            {Surface::kMain, Kind::kLamp, 207.0, -279.0, 38.0, 12.0, 0.0, kAmberLamp, "FLT|CONTR"},
            {Surface::kMain, Kind::kLamp, 125.0, -293.5, 38.0, 12.0, 0.0, kAmberLamp, "FUEL LOW"},
            {Surface::kMain, Kind::kLamp, 166.0, -293.5, 38.0, 12.0, 0.0, kAmberLamp, "AV BIT"},
            {Surface::kMain, Kind::kLamp, 207.0, -293.5, 38.0, 12.0, 0.0, kAmberLamp, "CHAFF"},
            {Surface::kMain, Kind::kLamp, 125.0, -308.0, 38.0, 12.0, 0.0, kAmberLamp, "L|BST|PUMP"},
            {Surface::kMain, Kind::kLamp, 166.0, -308.0, 38.0, 12.0, 0.0, kAmberLamp, "R|BST|PUMP"},
            {Surface::kMain, Kind::kLamp, 207.0, -308.0, 38.0, 12.0, 0.0, kAmberLamp, "OXY LOW"},
            {Surface::kMain, Kind::kLamp, 125.0, -322.5, 38.0, 12.0, 0.0, kAmberLamp, "CANOPY"},
            {Surface::kMain, Kind::kLamp, 166.0, -322.5, 38.0, 12.0, 0.0, kAmberLamp, "ANTI|SKID"},
            {Surface::kMain, Kind::kLamp, 207.0, -322.5, 38.0, 12.0, 0.0, kAmberLamp, "INLET"},
            // Beside the left knee: landing gear, flaps and brakes. Beside the right one: fuel.
            {Surface::kLeftAux, Kind::kPlate, -62.0, 262.0, 112.0, 118.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kText, -60.0, 313.0, 0.0, 3.4, 0.0, 0, "LANDING GEAR"},
            {Surface::kLeftAux, Kind::kText, -98.0, 254.0, 0.0, 2.8, 0.0, 0, "NOSE L R"},
            {Surface::kLeftAux, Kind::kButton, -96.0, 226.0, 13.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kLeftAux, Kind::kText, -96.0, 210.0, 0.0, 2.8, 0.0, 0, "WARN SIL"},
            {Surface::kLeftAux, Kind::kPlate, -62.0, 130.0, 112.0, 116.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kToggle, -95.0, 156.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -95.0, 140.0, 0.0, 3.0, 0.0, 0, "FLAP DN"},
            {Surface::kLeftAux, Kind::kText, -95.0, 172.0, 0.0, 3.0, 0.0, 0, "UP"},
            {Surface::kLeftAux, Kind::kToggle, -62.0, 156.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -62.0, 140.0, 0.0, 3.0, 0.0, 0, "LDG LT"},
            {Surface::kLeftAux, Kind::kToggle, -29.0, 156.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -29.0, 140.0, 0.0, 3.0, 0.0, 0, "ANTI SKID"},
            {Surface::kLeftAux, Kind::kToggle, -95.0, 110.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -95.0, 94.0, 0.0, 3.0, 0.0, 0, "PITCH RATIO"},
            {Surface::kLeftAux, Kind::kToggle, -62.0, 110.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -62.0, 94.0, 0.0, 3.0, 0.0, 0, "ROLL RATIO"},
            {Surface::kLeftAux, Kind::kLever, -26.0, 104.0, 18.0, 34.0, 0.0, 0xE0A010, ""},
            {Surface::kLeftAux, Kind::kText, -26.0, 80.0, 0.0, 2.8, 0.0, 0, "EMERG BRK"},
            {Surface::kRightAux, Kind::kPlate, 62.0, 262.0, 112.0, 118.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kText, 62.0, 313.0, 0.0, 3.4, 0.0, 0, "FUEL QTY"},
            {Surface::kRightAux, Kind::kCounter, 62.0, 291.0, 46.0, 13.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 62.0, 279.0, 0.0, 2.6, 0.0, 0, "TOTAL LBS"},
            {Surface::kRightAux, Kind::kCounter, 36.0, 262.0, 36.0, 11.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 36.0, 251.0, 0.0, 2.6, 0.0, 0, "LEFT"},
            {Surface::kRightAux, Kind::kCounter, 88.0, 262.0, 36.0, 11.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 88.0, 251.0, 0.0, 2.6, 0.0, 0, "RIGHT"},
            {Surface::kRightAux, Kind::kKnob, 62.0, 227.0, 20.0, 45.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 62.0, 209.0, 0.0, 3.0, 0.0, 0, "SELECT"},
            {Surface::kRightAux, Kind::kPlate, 62.0, 130.0, 112.0, 116.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kText, 36.0, 176.0, 0.0, 2.8, 0.0, 0, "CABIN ALT"},
            {Surface::kRightAux, Kind::kCounter, 36.0, 162.0, 40.0, 12.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 92.0, 176.0, 0.0, 2.8, 0.0, 0, "EMER VENT"},
            {Surface::kRightAux, Kind::kLever, 92.0, 150.0, 14.0, 28.0, 0.0, 0xE0A010, ""},
            {Surface::kRightAux, Kind::kLever, 34.0, 112.0, 16.0, 44.0, 0.0, 0x30343A, ""},
            {Surface::kRightAux, Kind::kText, 34.0, 82.0, 0.0, 3.0, 0.0, 0, "HOOK"},
            {Surface::kRightAux, Kind::kToggle, 88.0, 112.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 88.0, 96.0, 0.0, 3.0, 0.0, 0, "JFS"},
            // Left console, from front to back.
            {Surface::kLeftConsole, Kind::kPlate, -70.0, -65.0, 118.0, 110.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -70.0, -17.0, 0.0, 3.4, 0.0, 0, "CAS"},
            {Surface::kLeftConsole, Kind::kToggle, -30.0, -45.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -30.0, -61.0, 0.0, 3.0, 0.0, 0, "YAW"},
            {Surface::kLeftConsole, Kind::kToggle, -70.0, -45.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -70.0, -61.0, 0.0, 3.0, 0.0, 0, "ROLL"},
            {Surface::kLeftConsole, Kind::kToggle, -110.0, -45.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -110.0, -61.0, 0.0, 3.0, 0.0, 0, "PITCH"},
            {Surface::kLeftConsole, Kind::kButton, -50.0, -88.0, 13.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kLeftConsole, Kind::kText, -50.0, -102.0, 0.0, 3.0, 0.0, 0, "T/O TRIM"},
            {Surface::kLeftConsole, Kind::kToggle, -95.0, -86.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -95.0, -102.0, 0.0, 3.0, 0.0, 0, "TF COUPLE"},
            {Surface::kLeftConsole, Kind::kPlate, -195.0, -65.0, 104.0, 110.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -195.0, -17.0, 0.0, 3.4, 0.0, 0, "EXT LIGHTS"},
            {Surface::kLeftConsole, Kind::kKnob, -222.0, -45.0, 20.0, 60.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -222.0, -63.0, 0.0, 3.0, 0.0, 0, "POSITION"},
            {Surface::kLeftConsole, Kind::kKnob, -168.0, -45.0, 20.0, 30.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -168.0, -63.0, 0.0, 3.0, 0.0, 0, "FORM"},
            {Surface::kLeftConsole, Kind::kToggle, -222.0, -90.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -222.0, -106.0, 0.0, 3.0, 0.0, 0, "ANTI COLL"},
            {Surface::kLeftConsole, Kind::kToggle, -168.0, -90.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -168.0, -106.0, 0.0, 3.0, 0.0, 0, "VERT TAIL"},
            {Surface::kLeftConsole, Kind::kPlate, -140.0, -450.0, 250.0, 130.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -140.0, -392.0, 0.0, 3.4, 0.0, 0, "FUEL"},
            {Surface::kLeftConsole, Kind::kToggle, -40.0, -425.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -40.0, -441.0, 0.0, 3.0, 0.0, 0, "WING"},
            {Surface::kLeftConsole, Kind::kToggle, -80.0, -425.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -80.0, -441.0, 0.0, 3.0, 0.0, 0, "CTR"},
            {Surface::kLeftConsole, Kind::kToggle, -120.0, -425.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -120.0, -441.0, 0.0, 3.0, 0.0, 0, "CONF TANK"},
            {Surface::kLeftConsole, Kind::kToggle, -165.0, -425.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -165.0, -441.0, 0.0, 3.0, 0.0, 0, "DUMP"},
            {Surface::kLeftConsole, Kind::kToggle, -210.0, -425.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -210.0, -441.0, 0.0, 3.0, 0.0, 0, "SLIPWAY"},
            {Surface::kLeftConsole, Kind::kToggle, -245.0, -425.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -245.0, -441.0, 0.0, 3.0, 0.0, 0, "EXT XFER"},
            {Surface::kLeftConsole, Kind::kKnob, -50.0, -475.0, 22.0, 60.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -50.0, -494.0, 0.0, 3.0, 0.0, 0, "SEAT"},
            {Surface::kLeftConsole, Kind::kKnob, -105.0, -475.0, 18.0, 20.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -105.0, -492.0, 0.0, 3.0, 0.0, 0, "CAUTION"},
            {Surface::kLeftConsole, Kind::kKnob, -155.0, -475.0, 18.0, 40.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -155.0, -492.0, 0.0, 3.0, 0.0, 0, "ICS"},
            {Surface::kLeftConsole, Kind::kToggle, -210.0, -475.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -210.0, -491.0, 0.0, 3.0, 0.0, 0, "CRYPTO"},
            // Right console.
            {Surface::kRightConsole, Kind::kPlate, 70.0, -65.0, 118.0, 110.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 70.0, -17.0, 0.0, 3.4, 0.0, 0, "ENGINE"},
            {Surface::kRightConsole, Kind::kToggle, 30.0, -50.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 30.0, -66.0, 0.0, 3.0, 0.0, 0, "L GEN"},
            {Surface::kRightConsole, Kind::kToggle, 70.0, -50.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 70.0, -66.0, 0.0, 3.0, 0.0, 0, "EMER GEN"},
            {Surface::kRightConsole, Kind::kToggle, 110.0, -50.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 110.0, -66.0, 0.0, 3.0, 0.0, 0, "R GEN"},
            {Surface::kRightConsole, Kind::kToggle, 30.0, -93.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 30.0, -109.0, 0.0, 3.0, 0.0, 0, "L ENG"},
            {Surface::kRightConsole, Kind::kToggle, 70.0, -93.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 70.0, -109.0, 0.0, 3.0, 0.0, 0, "STARTER"},
            {Surface::kRightConsole, Kind::kToggle, 110.0, -93.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 110.0, -109.0, 0.0, 3.0, 0.0, 0, "R ENG"},
            {Surface::kRightConsole, Kind::kPlate, 195.0, -65.0, 104.0, 110.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 195.0, -17.0, 0.0, 3.4, 0.0, 0, "AIR COND"},
            {Surface::kRightConsole, Kind::kKnob, 168.0, -45.0, 20.0, 30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 168.0, -63.0, 0.0, 3.0, 0.0, 0, "TEMP"},
            {Surface::kRightConsole, Kind::kKnob, 222.0, -45.0, 20.0, -30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 222.0, -63.0, 0.0, 3.0, 0.0, 0, "FLOW"},
            {Surface::kRightConsole, Kind::kToggle, 168.0, -90.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 168.0, -106.0, 0.0, 3.0, 0.0, 0, "WSHLD"},
            {Surface::kRightConsole, Kind::kKnob, 222.0, -88.0, 18.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 222.0, -105.0, 0.0, 3.0, 0.0, 0, "AIR SRC"},
            {Surface::kRightConsole, Kind::kPlate, 130.0, -190.0, 234.0, 110.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 130.0, -142.0, 0.0, 3.4, 0.0, 0, "INTERIOR LIGHTS"},
            {Surface::kRightConsole, Kind::kKnob, 35.0, -170.0, 18.0, 60.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 35.0, -187.0, 0.0, 3.0, 0.0, 0, "CONSOLE"},
            {Surface::kRightConsole, Kind::kKnob, 80.0, -170.0, 18.0, 60.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 80.0, -187.0, 0.0, 3.0, 0.0, 0, "INST PNL"},
            {Surface::kRightConsole, Kind::kKnob, 125.0, -170.0, 18.0, 40.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 125.0, -187.0, 0.0, 3.0, 0.0, 0, "UFC BKLT"},
            {Surface::kRightConsole, Kind::kKnob, 170.0, -170.0, 18.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 170.0, -187.0, 0.0, 3.0, 0.0, 0, "STORM FLD"},
            {Surface::kRightConsole, Kind::kKnob, 215.0, -170.0, 18.0, 80.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 215.0, -187.0, 0.0, 3.0, 0.0, 0, "CHART"},
            {Surface::kRightConsole, Kind::kToggle, 35.0, -216.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 35.0, -232.0, 0.0, 3.0, 0.0, 0, "DAY NIGHT"},
            {Surface::kRightConsole, Kind::kToggle, 80.0, -216.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 80.0, -232.0, 0.0, 3.0, 0.0, 0, "LT TEST"},
            {Surface::kRightConsole, Kind::kCard, 170.0, -216.0, 110.0, 30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kPlate, 130.0, -330.0, 234.0, 120.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 130.0, -277.0, 0.0, 3.4, 0.0, 0, "SENSORS"},
            {Surface::kRightConsole, Kind::kToggle, 35.0, -310.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 35.0, -326.0, 0.0, 3.0, 0.0, 0, "NAV FLIR"},
            {Surface::kRightConsole, Kind::kToggle, 80.0, -310.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 80.0, -326.0, 0.0, 3.0, 0.0, 0, "TGT FLIR"},
            {Surface::kRightConsole, Kind::kToggle, 125.0, -310.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 125.0, -326.0, 0.0, 3.0, 0.0, 0, "LASER"},
            {Surface::kRightConsole, Kind::kKnob, 205.0, -312.0, 30.0, 45.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 205.0, -335.0, 0.0, 3.0, 0.0, 0, "INS"},
            {Surface::kRightConsole, Kind::kKnob, 50.0, -358.0, 24.0, 45.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 50.0, -378.0, 0.0, 3.0, 0.0, 0, "RADAR"},
            {Surface::kRightConsole, Kind::kKnob, 120.0, -358.0, 20.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 120.0, -376.0, 0.0, 3.0, 0.0, 0, "TF RDR"},
            {Surface::kRightConsole, Kind::kPlate, 140.0, -640.0, 250.0, 160.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 140.0, -567.0, 0.0, 3.4, 0.0, 0, "OXYGEN"},
            {Surface::kRightConsole, Kind::kKnob, 80.0, -610.0, 22.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 80.0, -629.0, 0.0, 3.0, 0.0, 0, "SUPPLY"},
            {Surface::kRightConsole, Kind::kKnob, 140.0, -610.0, 22.0, 30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 140.0, -629.0, 0.0, 3.0, 0.0, 0, "DILUTER"},
            {Surface::kRightConsole, Kind::kKnob, 200.0, -610.0, 22.0, 50.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 200.0, -629.0, 0.0, 3.0, 0.0, 0, "EMERGENCY"},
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
    solid.plate({mm(-318, -352), mm(-90, -352), mm(-90, -310), mm(90, -310), mm(90, -352), mm(318, -352),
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
    solid.box({-0.071, -0.133, -0.07}, {0.071, -0.007, -0.0005}, kBlack);
    solid.box({-0.100, -0.030, -0.20}, {0.100, 0.024, -0.02}, kGlareshield);
    // Behind the instruments between the knees, and their foot.
    solid.set_frame(surface_place(Surface::kPedestal));
    solid.box({-0.092, -0.124, -0.06}, {0.092, -0.044, -0.0005}, kPanelGray);
    solid.set_frame(glm::dmat4(1.0));
    solid.skin({ring({0.0, 0.71, -3.445}, {0.075, 0.0, 0.0}, {0.0, 0.0, 0.040}, 8.0),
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
    HudGlass glass = f15e_cockpit().hud;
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
    return moved(solid.take(), kToF15);
}

core::MeshData part(CockpitPart part) {
    if (part != CockpitPart::kStick) {
        return moved(glass_part(part), kToF15);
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
    return moved(stick, kToF15);
}

PartPose pose(CockpitPart part, const CockpitReadings& readings, double local_time_h) {
    if (part != CockpitPart::kStick) {
        return moved(glass_part_pose(part, readings, local_time_h), kToF15);
    }
    const auto about = [](double angle_rad, const glm::dvec3& axis) {
        return glm::rotate(glm::translate(glm::dmat4(1.0), kStickPivotM), angle_rad, axis) *
               glm::translate(glm::dmat4(1.0), -kStickPivotM);
    };
    PartPose stick;
    stick.motion = about(readings.hands.pitch * glm::radians(10.0), {1.0, 0.0, 0.0}) *
                   about(-readings.hands.roll * glm::radians(12.0), {0.0, 0.0, 1.0});
    return moved(stick, kToF15);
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

const CockpitDesign& f15e_cockpit() {
    static const CockpitDesign design = [] {
        HudGlass glass = hud_glass();
        glass.center = glm::dvec3(kToF15 * glm::dvec4(0.0, 1.198, -3.42, 1.0));
        return CockpitDesign{
            .eye_body_m = kEyeBodyM,
            .hud = glass,
            .items = all_items().items,
            .body_from_surface = f15_body_from_surface,
            .body_from_gear_hinge = kToF15 * glass_gear_hinge(),
            .parts = kParts,
            .structure = structure,
            .part = part,
            .part_pose = pose,
            .display_faces = [] { return glass_faces(kDisplays, kSheetPx, f15_body_from_surface); },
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

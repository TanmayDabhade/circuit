#include "game/cockpit_design.h"
#include "game/cockpit_f15e_shapes.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_panels.h"
#include "game/cockpit_pieces.h"
#include "game/glass_displays.h"
#include "game/solid_builder.h"

#include <array>
#include <glm/ext/matrix_transform.hpp>
#include <glm/trigonometric.hpp>
#include <vector>

namespace circuit::game {
namespace {

// Which switch is where is read from the pictures in the manual of a simulator: docs/reference/F15E.md.
// Everything is built around the eye of the F-16C's pilot, and kToF15 moves it.

constexpr glm::dvec3 kEyeBodyM{0.0, 1.50, -5.60};
const glm::dmat4 kToF15 = glm::translate(glm::dmat4(1.0), kEyeBodyM - kPilotEyeBodyM);

glm::dmat4 f15_body_from_surface(Surface surface) {
    return kToF15 * f15_surface(surface);
}

constexpr GlassDisplay dial(const RoundInstrument& at, glm::uvec2 sheet_from, GlassPage page) {
    return {Surface::kMain, at.middle_mm, {2.0 * at.radius_mm, 2.0 * at.radius_mm}, sheet_from, {100, 100},
            page,           false};
}

constexpr double kInchMm = 25.4;
constexpr glm::uvec2 kSheetPx{640, 740};
constexpr std::array<GlassDisplay, 12> kDisplays{{
    // Two multi-purpose displays, 6 by 6 inches, and the colour display between them, 5 by 5.
    {Surface::kMain,
     {-184.0, -150.0},
     {6 * kInchMm, 6 * kInchMm},
     {0, 0},
     {320, 320},
     GlassPage::kStores,
     true},
    {Surface::kMain,
     {184.0, -150.0},
     {6 * kInchMm, 6 * kInchMm},
     {320, 0},
     {320, 320},
     GlassPage::kAttitude,
     true},
    {Surface::kPedestal,
     {0.0, -112.0},
     {5 * kInchMm, 5 * kInchMm},
     {0, 320},
     {320, 320},
     GlassPage::kSituation,
     true},
    // Engine monitor, and the round instruments.
    {Surface::kMain, {179.0, -304.0}, {80.0, 82.0}, {320, 320}, {210, 216}, GlassPage::kEngineDigits, false},
    dial(kF15Dials[0], {0, 640}, GlassPage::kAirspeedDial),
    dial(kF15Dials[1], {100, 640}, GlassPage::kAttitudeDial),
    dial(kF15Dials[2], {200, 640}, GlassPage::kAltitudeDial),
    dial(kF15Dials[3], {300, 640}, GlassPage::kAngleOfAttackDial),
    dial(kF15Dials[4], {400, 640}, GlassPage::kClimbDial),
    dial(kF15Dials[5], {500, 640}, GlassPage::kClockDial),
    dial(kF15Dials[6], {320, 540}, GlassPage::kCabinDial),
    dial(kF15Dials[7], {420, 540}, GlassPage::kFuelDial),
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
        constexpr std::uint32_t kPaleKnob = 0xA2A4A6;
        constexpr std::uint32_t kBluePlate = 0x3B4149;
        constexpr std::uint32_t kWhiteText = 0xD8DCDC;
        constexpr std::uint32_t kRedText = 0xE0482C;
        const std::array others = std::to_array<CockpitItem>({
            // Up-front control: six lines with a button at each end, the keypad, both radios.
            {Surface::kIcp, Kind::kPlate, 0.0, -65.5, 174.0, 135.0, 0.0, 1, ""},
            {Surface::kIcp, Kind::kCounter, 0.0, -5.5, 106.0, 9.0, 0.0, kWhiteText,
             "LAW OFF          STR 1A"},
            {Surface::kIcp, Kind::kLegendKey, -63.0, -5.5, 10.0, 7.5, 0.0, 0x8E9094, ""},
            {Surface::kIcp, Kind::kLegendKey, 63.0, -5.5, 10.0, 7.5, 0.0, 0x8E9094, ""},
            {Surface::kIcp, Kind::kCounter, 0.0, -15.7, 106.0, 9.0, 0.0, kRedText, "TCN OFF         A/P OFF"},
            {Surface::kIcp, Kind::kLegendKey, -63.0, -15.7, 10.0, 7.5, 0.0, 0x8E9094, ""},
            {Surface::kIcp, Kind::kLegendKey, 63.0, -15.7, 10.0, 7.5, 0.0, 0x8E9094, ""},
            {Surface::kIcp, Kind::kCounter, 0.0, -25.9, 106.0, 9.0, 0.0, kRedText, "IFF OFF         AAI/EID"},
            {Surface::kIcp, Kind::kLegendKey, -63.0, -25.9, 10.0, 7.5, 0.0, 0x8E9094, ""},
            {Surface::kIcp, Kind::kLegendKey, 63.0, -25.9, 10.0, 7.5, 0.0, 0x8E9094, ""},
            {Surface::kIcp, Kind::kCounter, 0.0, -36.1, 106.0, 9.0, 0.0, kRedText, "TF OFF          N-F OFF"},
            {Surface::kIcp, Kind::kLegendKey, -63.0, -36.1, 10.0, 7.5, 0.0, 0x8E9094, ""},
            {Surface::kIcp, Kind::kLegendKey, 63.0, -36.1, 10.0, 7.5, 0.0, 0x8E9094, ""},
            {Surface::kIcp, Kind::kCounter, 0.0, -46.3, 106.0, 9.0, 0.0, kWhiteText,
             "U 228.100     V 127.500"},
            {Surface::kIcp, Kind::kLegendKey, -63.0, -46.3, 10.0, 7.5, 0.0, 0x8E9094, ""},
            {Surface::kIcp, Kind::kLegendKey, 63.0, -46.3, 10.0, 7.5, 0.0, 0x8E9094, ""},
            {Surface::kIcp, Kind::kCounter, 0.0, -56.5, 106.0, 9.0, 0.0, kWhiteText,
             "1                     1"},
            {Surface::kIcp, Kind::kLegendKey, -38.0, -72.0, 16.5, 12.0, 0.0, 0, "GREC|C/M"},
            {Surface::kIcp, Kind::kLegendKey, -19.0, -72.0, 16.5, 12.0, 0.0, 0, "A|1"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -72.0, 16.5, 12.0, 0.0, 0, "N|2"},
            {Surface::kIcp, Kind::kLegendKey, 19.0, -72.0, 16.5, 12.0, 0.0, 0, "B|3"},
            {Surface::kIcp, Kind::kLegendKey, 38.0, -72.0, 16.5, 12.0, 0.0, 0, "GREC|C/M"},
            {Surface::kIcp, Kind::kLegendKey, -38.0, -86.0, 16.5, 12.0, 0.0, 0, "MARK"},
            {Surface::kIcp, Kind::kLegendKey, -19.0, -86.0, 16.5, 12.0, 0.0, 0, "W|4"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -86.0, 16.5, 12.0, 0.0, 0, "M|5"},
            {Surface::kIcp, Kind::kLegendKey, 19.0, -86.0, 16.5, 12.0, 0.0, 0, "E|6"},
            {Surface::kIcp, Kind::kLegendKey, 38.0, -86.0, 16.5, 12.0, 0.0, 0, "I/P"},
            {Surface::kIcp, Kind::kLegendKey, -38.0, -100.0, 16.5, 12.0, 0.0, 0, "."},
            {Surface::kIcp, Kind::kLegendKey, -19.0, -100.0, 16.5, 12.0, 0.0, 0, ":|7"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -100.0, 16.5, 12.0, 0.0, 0, "S|8"},
            {Surface::kIcp, Kind::kLegendKey, 19.0, -100.0, 16.5, 12.0, 0.0, 0, "C|9"},
            {Surface::kIcp, Kind::kLegendKey, 38.0, -100.0, 16.5, 12.0, 0.0, 0, "SHF"},
            {Surface::kIcp, Kind::kLegendKey, -38.0, -114.0, 16.5, 12.0, 0.0, 0, "A/P"},
            {Surface::kIcp, Kind::kLegendKey, -19.0, -114.0, 16.5, 12.0, 0.0, 0, "CLR"},
            {Surface::kIcp, Kind::kLegendKey, 0.0, -114.0, 16.5, 12.0, 0.0, 0, "-|0"},
            {Surface::kIcp, Kind::kLegendKey, 19.0, -114.0, 16.5, 12.0, 0.0, 0, "DATA"},
            {Surface::kIcp, Kind::kLegendKey, 38.0, -114.0, 16.5, 12.0, 0.0, 0, "MENU"},
            {Surface::kIcp, Kind::kKnob, -70.0, -66.0, 13.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kIcp, Kind::kText, -70.0, -77.0, 0.0, 2.4, 0.0, 0, "VOL"},
            {Surface::kIcp, Kind::kText, -70.0, -81.0, 0.0, 2.2, 0.0, 0, "R1  R3"},
            {Surface::kIcp, Kind::kKnob, -70.0, -91.0, 15.0, 30.0, 0.0, kPaleKnob, ""},
            {Surface::kIcp, Kind::kKnob, 70.0, -66.0, 13.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kIcp, Kind::kText, 70.0, -77.0, 0.0, 2.4, 0.0, 0, "VOL"},
            {Surface::kIcp, Kind::kText, 70.0, -81.0, 0.0, 2.2, 0.0, 0, "R2  R4"},
            {Surface::kIcp, Kind::kKnob, 70.0, -91.0, 15.0, -30.0, 0.0, kPaleKnob, ""},
            {Surface::kIcp, Kind::kText, -70.0, -104.0, 0.0, 2.4, 0.0, 0, "BRT"},
            {Surface::kIcp, Kind::kKnob, -70.0, -114.0, 13.0, 50.0, 0.0, kPaleKnob, ""},
            {Surface::kIcp, Kind::kLegendKey, 70.0, -113.0, 16.0, 12.0, 0.0, 0, "EMIS|LMT"},
            // Below it the head-up display and its four modes.
            {Surface::kMain, Kind::kPlate, 0.0, -172.0, 150.0, 54.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kText, -60.0, -150.0, 0.0, 2.4, 0.0, 0, "BRT"},
            {Surface::kMain, Kind::kKnob, -60.0, -160.0, 14.0, 40.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, -69.0, -170.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kMain, Kind::kToggle, -34.0, -160.0, 11.0, 1.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, -45.0, -154.0, 0.0, 2.0, 0.0, 0, "NORM"},
            {Surface::kMain, Kind::kText, -45.0, -160.0, 0.0, 2.0, 0.0, 0, "REJ 1"},
            {Surface::kMain, Kind::kText, -45.0, -166.0, 0.0, 2.0, 0.0, 0, "REJ 2"},
            {Surface::kMain, Kind::kText, -4.0, -149.0, 0.0, 2.8, 0.0, 0, "HUD"},
            {Surface::kMain, Kind::kToggle, -4.0, -160.0, 11.0, 0.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, -16.0, -154.0, 0.0, 2.0, 0.0, 0, "DAY"},
            {Surface::kMain, Kind::kText, -16.0, -160.0, 0.0, 2.0, 0.0, 0, "AUTO"},
            {Surface::kMain, Kind::kText, -16.0, -166.0, 0.0, 2.0, 0.0, 0, "NIGHT"},
            {Surface::kMain, Kind::kButton, 17.0, -160.0, 7.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kMain, Kind::kText, 17.0, -151.0, 0.0, 2.2, 0.0, 0, "BIT"},
            {Surface::kMain, Kind::kText, 38.0, -150.0, 0.0, 2.4, 0.0, 0, "BRT"},
            {Surface::kMain, Kind::kKnob, 38.0, -160.0, 14.0, 20.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, 62.0, -150.0, 0.0, 2.4, 0.0, 0, "CONT"},
            {Surface::kMain, Kind::kKnob, 62.0, -160.0, 14.0, -20.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, 50.0, -169.0, 0.0, 2.2, 0.0, 0, "VIDEO"},
            {Surface::kMain, Kind::kLegendKey, -45.0, -186.0, 20.0, 11.0, 0.0, 0, "A/A"},
            {Surface::kMain, Kind::kLegendKey, -15.0, -186.0, 20.0, 11.0, 0.0, 0, "A/G"},
            {Surface::kMain, Kind::kLegendKey, 15.0, -186.0, 20.0, 11.0, 0.0, 0, "NAV"},
            {Surface::kMain, Kind::kLegendKey, 45.0, -186.0, 20.0, 11.0, 0.0, 0, "INST"},
            // Lights over the displays.
            {Surface::kMain, Kind::kLamp, -113.0, -34.0, 24.0, 18.0, 0.0, kAmberLamp, "MASTER|CAUTION"},
            {Surface::kMain, Kind::kLamp, -143.0, -37.0, 24.0, 11.0, 0.0, kAmberLamp, "EMIS LMT"},
            {Surface::kMain, Kind::kLamp, -172.0, -41.0, 24.0, 10.0, 0.0, kGreenLamp, "AR READY"},
            {Surface::kMain, Kind::kLamp, 108.0, -39.0, 21.0, 12.0, 0.0, kRedLamp, "AI"},
            {Surface::kMain, Kind::kLamp, 131.0, -39.0, 21.0, 12.0, 0.0, kRedLamp, "SAM"},
            {Surface::kMain, Kind::kLamp, 154.0, -39.0, 21.0, 12.0, 0.0, kRedLamp, "LOW ALT"},
            {Surface::kMain, Kind::kLamp, 177.0, -39.0, 21.0, 12.0, 0.0, kRedLamp, "TF FAIL"},
            {Surface::kMain, Kind::kLamp, 200.0, -39.0, 21.0, 12.0, 0.0, kRedLamp, "CANOPY|UNLOCKED"},
            // Left of the left display: fire.
            {Surface::kMain, Kind::kText, -297.0, -107.5, 0.0, 2.4, 0.0, 0, "DISCHARGE"},
            {Surface::kMain, Kind::kToggle, -297.0, -127.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, -283.0, -127.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kMain, Kind::kText, -297.0, -146.5, 0.0, 2.4, 0.0, 0, "TEST"},
            {Surface::kMain, Kind::kText, -297.0, -152.0, 0.0, 2.4, 0.0, 0, "AMAD"},
            {Surface::kMain, Kind::kLegendKey, -297.0, -162.0, 17.0, 15.0, 0.0, 0, "PUSH"},
            {Surface::kMain, Kind::kText, -297.0, -174.5, 0.0, 2.4, 0.0, 0, "L  ENGINE  R"},
            {Surface::kMain, Kind::kLegendKey, -307.0, -186.0, 17.0, 15.0, 0.0, 0, "PUSH"},
            {Surface::kMain, Kind::kLegendKey, -287.0, -186.0, 17.0, 15.0, 0.0, 0, "PUSH"},
            {Surface::kMain, Kind::kLamp, -307.0, -203.0, 18.0, 10.0, 0.0, kRedLamp, "AB BURN|THRU L"},
            {Surface::kMain, Kind::kLamp, -287.0, -203.0, 18.0, 10.0, 0.0, kRedLamp, "AB BURN|THRU R"},
            // Right of the right one: laser and autopilot.
            {Surface::kMain, Kind::kLamp, 287.0, -119.0, 18.0, 11.0, 0.0, kAmberLamp, "SPARE"},
            {Surface::kMain, Kind::kLamp, 307.0, -119.0, 18.0, 11.0, 0.0, kAmberLamp, "SPARE"},
            {Surface::kMain, Kind::kLamp, 287.0, -132.0, 18.0, 11.0, 0.0, kAmberLamp, "LASER|ARMED"},
            {Surface::kMain, Kind::kLamp, 307.0, -132.0, 18.0, 11.0, 0.0, kGreenLamp, "AUTO|PLT"},
            // Under the left display: armament. The round instruments are displays.
            {Surface::kMain, Kind::kPlate, -287.0, -300.0, 54.0, 104.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kText, -287.0, -254.0, 0.0, 3.0, 0.0, 0, "ARMT"},
            {Surface::kMain, Kind::kKnob, -287.0, -283.0, 24.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, -287.0, -264.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kMain, Kind::kText, -301.0, -267.0, 0.0, 2.2, 0.0, 0, "ALTN"},
            {Surface::kMain, Kind::kText, -306.0, -275.0, 0.0, 2.2, 0.0, 0, "MAN"},
            {Surface::kMain, Kind::kText, -270.0, -268.0, 0.0, 2.2, 0.0, 0, "COMBAT"},
            {Surface::kMain, Kind::kText, -267.0, -278.0, 0.0, 2.2, 0.0, 0, "A/A"},
            {Surface::kMain, Kind::kText, -267.0, -287.0, 0.0, 2.2, 0.0, 0, "A/G"},
            {Surface::kMain, Kind::kText, -287.0, -300.5, 0.0, 2.4, 0.0, 0, "SEL JETT"},
            {Surface::kMain, Kind::kText, -287.0, -309.0, 0.0, 2.6, 0.0, 0, "MASTER ARM"},
            {Surface::kMain, Kind::kToggle, -287.0, -324.0, 13.0, -1.0, 0.0, 0, "", true},
            {Surface::kMain, Kind::kText, -270.0, -318.0, 0.0, 2.6, 0.0, 0, "ARM"},
            {Surface::kMain, Kind::kText, -287.0, -339.5, 0.0, 2.6, 0.0, 0, "SAFE"},
            {Surface::kMain, Kind::kLegendButton, -133.0, -323.0, 26.0, 0.0, 0.0, 0, "PUSH TO|JETT"},
            {Surface::kMain, Kind::kText, -133.0, -350.0, 0.0, 2.6, 0.0, 0, "EMERG JETT"},
            // Under the right one: data module, engines, fuel.
            {Surface::kMain, Kind::kPlate, 190.0, -246.0, 150.0, 9.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, 212.0, -246.0, 0.0, 2.4, 0.0, 0, "DTM RECEPTACLE"},
            {Surface::kMain, Kind::kLegendKey, 138.0, -246.0, 24.0, 7.0, 0.0, 0, "PUSH REL"},
            {Surface::kMain, Kind::kPlate, 179.0, -301.0, 92.0, 96.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kText, 179.0, -257.0, 0.0, 2.6, 0.0, 0, "ENGINE"},
            {Surface::kMain, Kind::kPlate, 270.0, -301.0, 80.0, 96.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kText, 262.0, -256.5, 0.0, 2.6, 0.0, 0, "FUEL QTY"},
            {Surface::kMain, Kind::kKnob, 301.0, -262.0, 11.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, 301.0, -272.0, 0.0, 2.2, 0.0, 0, "BINGO"},
            {Surface::kMain, Kind::kKnob, 270.0, -325.0, 17.0, -50.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, 270.0, -311.0, 0.0, 2.2, 0.0, 0, "TANK 1"},
            {Surface::kMain, Kind::kText, 247.0, -316.0, 0.0, 2.2, 0.0, 0, "INTL WNG"},
            {Surface::kMain, Kind::kText, 247.0, -325.0, 0.0, 2.2, 0.0, 0, "FEED"},
            {Surface::kMain, Kind::kText, 250.0, -334.0, 0.0, 2.2, 0.0, 0, "BIT"},
            {Surface::kMain, Kind::kText, 293.0, -316.0, 0.0, 2.2, 0.0, 0, "EXT WNG"},
            {Surface::kMain, Kind::kText, 293.0, -325.0, 0.0, 2.2, 0.0, 0, "EXT CTR"},
            {Surface::kMain, Kind::kText, 291.0, -334.0, 0.0, 2.2, 0.0, 0, "CONF TANK"},
            // At the left knee: gear, hook and pitch ratio.
            {Surface::kLeftAux, Kind::kPlate, -92.0, 252.0, 68.0, 136.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kText, -80.0, 283.0, 0.0, 3.0, 0.0, 0, "UP"},
            {Surface::kLeftAux, Kind::kText, -80.0, 220.0, 0.0, 3.0, 0.0, 0, "DN"},
            {Surface::kLeftAux, Kind::kText, -92.0, 190.0, 0.0, 3.2, 0.0, 0, "LDG GR"},
            {Surface::kLeftAux, Kind::kButton, -70.0, 250.0, 11.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kLeftAux, Kind::kText, -70.0, 240.0, 0.0, 2.2, 0.0, 0, "WARN TONE"},
            {Surface::kLeftAux, Kind::kText, -70.0, 236.0, 0.0, 2.2, 0.0, 0, "SILENCE"},
            {Surface::kLeftAux, Kind::kPlate, -30.0, 244.0, 50.0, 128.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kText, -30.0, 272.0, 0.0, 2.6, 0.0, 0, "PITCH RATIO"},
            {Surface::kLeftAux, Kind::kToggle, -30.0, 240.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -30.0, 251.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftAux, Kind::kText, -30.0, 227.5, 0.0, 2.2, 0.0, 0, "EMERG"},
            {Surface::kLeftAux, Kind::kPlate, -160.0, 262.0, 60.0, 100.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kText, -172.0, 300.0, 0.0, 3.2, 0.0, 0, "HOOK"},
            {Surface::kLeftAux, Kind::kToggle, -160.0, 280.0, 14.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -146.0, 288.0, 0.0, 2.8, 0.0, 0, "UP"},
            {Surface::kLeftAux, Kind::kText, -143.0, 272.0, 0.0, 2.8, 0.0, 0, "DOWN"},
            {Surface::kLeftAux, Kind::kText, -160.0, 256.0, 0.0, 2.8, 0.0, 0, "FLAPS"},
            {Surface::kLeftAux, Kind::kLamp, -172.0, 244.0, 20.0, 11.0, 0.0, kAmberLamp, "TRANSIT"},
            {Surface::kLeftAux, Kind::kLamp, -148.0, 244.0, 20.0, 11.0, 0.0, kGreenLamp, "DOWN"},
            // At the right knee: starter, parking brake, and the lights for faults.
            {Surface::kRightAux, Kind::kPlate, 62.0, 260.0, 108.0, 112.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kColumnText, 14.0, 264.0, 0.0, 3.4, 0.0, 0, "JET FUEL"},
            {Surface::kRightAux, Kind::kText, 88.0, 292.0, 0.0, 3.0, 0.0, 0, "BRAKE HOLD"},
            {Surface::kRightAux, Kind::kToggle, 88.0, 262.0, 14.0, -1.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 88.0, 273.5, 0.0, 2.2, 0.0, 0, "ON"},
            {Surface::kRightAux, Kind::kText, 88.0, 249.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightAux, Kind::kPlate, 154.0, 250.0, 60.0, 124.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kLamp, 141.0, 298.5, 24.5, 12.0, 0.0, kGreenLamp, "PROGRAM"},
            {Surface::kRightAux, Kind::kLamp, 167.0, 298.5, 24.5, 12.0, 0.0, kAmberLamp, "MINIMUM"},
            {Surface::kRightAux, Kind::kLamp, 141.0, 284.7, 24.5, 12.0, 0.0, kAmberLamp, "CHAFF"},
            {Surface::kRightAux, Kind::kLamp, 167.0, 284.7, 24.5, 12.0, 0.0, kAmberLamp, "FLARE"},
            {Surface::kRightAux, Kind::kLamp, 141.0, 270.9, 24.5, 12.0, 0.0, kAmberLamp, "EMER BST|ON"},
            {Surface::kRightAux, Kind::kLamp, 167.0, 270.9, 24.5, 12.0, 0.0, kAmberLamp, "BST SYS|MAL"},
            {Surface::kRightAux, Kind::kLamp, 141.0, 257.1, 24.5, 12.0, 0.0, kAmberLamp, "SPARE"},
            {Surface::kRightAux, Kind::kLamp, 167.0, 257.1, 24.5, 12.0, 0.0, kAmberLamp, "FUEL LOW"},
            {Surface::kRightAux, Kind::kLamp, 141.0, 243.3, 24.5, 12.0, 0.0, kAmberLamp, "L GEN"},
            {Surface::kRightAux, Kind::kLamp, 167.0, 243.3, 24.5, 12.0, 0.0, kAmberLamp, "R GEN"},
            {Surface::kRightAux, Kind::kLamp, 141.0, 229.5, 24.5, 12.0, 0.0, kAmberLamp, "ENGINE"},
            {Surface::kRightAux, Kind::kLamp, 167.0, 229.5, 24.5, 12.0, 0.0, kAmberLamp, "FLT|CONTR"},
            {Surface::kRightAux, Kind::kLamp, 141.0, 215.7, 24.5, 12.0, 0.0, kAmberLamp, "HYD"},
            {Surface::kRightAux, Kind::kLamp, 167.0, 215.7, 24.5, 12.0, 0.0, kAmberLamp, "AV BIT"},
            {Surface::kRightAux, Kind::kLamp, 141.0, 201.9, 24.5, 12.0, 0.0, kAmberLamp, "DSP FLO|LO"},
            {Surface::kRightAux, Kind::kLamp, 167.0, 201.9, 24.5, 12.0, 0.0, kAmberLamp, "OXYGEN"},
            // Left console, inner row: control augmentation, lights outside, sensors.
            {Surface::kLeftConsole, Kind::kPlate, -68.0, -38.0, 116.0, 66.0, 0.0, kBluePlate, ""},
            {Surface::kLeftConsole, Kind::kText, -68.0, -67.0, 0.0, 2.8, 0.0, 0, "CAS"},
            {Surface::kLeftConsole, Kind::kToggle, -106.0, -26.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -106.0, -13.0, 0.0, 2.6, 0.0, 0, "YAW"},
            {Surface::kLeftConsole, Kind::kText, -106.0, -38.5, 0.0, 2.2, 0.0, 0, "RESET"},
            {Surface::kLeftConsole, Kind::kToggle, -76.0, -26.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -76.0, -13.0, 0.0, 2.6, 0.0, 0, "ROLL"},
            {Surface::kLeftConsole, Kind::kText, -76.0, -38.5, 0.0, 2.2, 0.0, 0, "RESET"},
            {Surface::kLeftConsole, Kind::kToggle, -46.0, -26.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -46.0, -13.0, 0.0, 2.6, 0.0, 0, "PITCH"},
            {Surface::kLeftConsole, Kind::kText, -46.0, -38.5, 0.0, 2.2, 0.0, 0, "RESET"},
            {Surface::kLeftConsole, Kind::kToggle, -96.0, -54.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -82.0, -54.0, 0.0, 2.2, 0.0, 0, "TF CPL"},
            {Surface::kLeftConsole, Kind::kButton, -60.0, -54.0, 11.0, 0.0, 0.0, 0x8C9092, ""},
            {Surface::kLeftConsole, Kind::kLamp, -38.0, -54.0, 20.0, 10.0, 0.0, kGreenLamp, "T/O TRIM"},
            {Surface::kLeftConsole, Kind::kPlate, -68.0, -409.0, 116.0, 72.0, 0.0, kBluePlate, ""},
            {Surface::kLeftConsole, Kind::kText, -68.0, -441.0, 0.0, 2.8, 0.0, 0, "EXT LT"},
            {Surface::kLeftConsole, Kind::kKnob, -104.0, -404.0, 20.0, 50.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -104.0, -388.0, 0.0, 2.4, 0.0, 0, "FORMATION"},
            {Surface::kLeftConsole, Kind::kKnob, -32.0, -404.0, 20.0, 30.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -32.0, -388.0, 0.0, 2.4, 0.0, 0, "POSITION"},
            {Surface::kLeftConsole, Kind::kText, -68.0, -379.0, 0.0, 2.4, 0.0, 0, "ANTI COLL"},
            {Surface::kLeftConsole, Kind::kToggle, -68.0, -392.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -68.0, -407.0, 0.0, 2.4, 0.0, 0, "VERT TAIL"},
            {Surface::kLeftConsole, Kind::kToggle, -68.0, -421.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -104.0, -421.0, 0.0, 2.2, 0.0, 0, "OFF  BRT"},
            {Surface::kLeftConsole, Kind::kText, -32.0, -421.0, 0.0, 2.2, 0.0, 0, "OFF  FLASH"},
            {Surface::kLeftConsole, Kind::kPlate, -68.0, -510.0, 116.0, 124.0, 0.0, kBluePlate, ""},
            {Surface::kLeftConsole, Kind::kText, -68.0, -567.0, 0.0, 2.8, 0.0, 0, "SENSOR"},
            {Surface::kLeftConsole, Kind::kToggle, -106.0, -476.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -106.0, -458.5, 0.0, 2.6, 0.0, 0, "TF RDR"},
            {Surface::kLeftConsole, Kind::kText, -106.0, -464.5, 0.0, 2.2, 0.0, 0, "ON"},
            {Surface::kLeftConsole, Kind::kText, -106.0, -488.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kToggle, -70.0, -476.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -70.0, -458.5, 0.0, 2.6, 0.0, 0, "RDR ALT"},
            {Surface::kLeftConsole, Kind::kText, -70.0, -464.5, 0.0, 2.2, 0.0, 0, "ORIDE"},
            {Surface::kLeftConsole, Kind::kText, -70.0, -488.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kKnob, -32.0, -476.0, 22.0, 45.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -32.0, -458.0, 0.0, 2.4, 0.0, 0, "RADAR"},
            {Surface::kLeftConsole, Kind::kKnob, -104.0, -514.0, 22.0, -30.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -104.0, -497.0, 0.0, 2.4, 0.0, 0, "INS"},
            {Surface::kLeftConsole, Kind::kKnob, -64.0, -514.0, 20.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -64.0, -498.0, 0.0, 2.4, 0.0, 0, "GAIN"},
            {Surface::kLeftConsole, Kind::kToggle, -30.0, -514.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -30.0, -496.5, 0.0, 2.6, 0.0, 0, "NAV FLIR"},
            {Surface::kLeftConsole, Kind::kText, -30.0, -502.5, 0.0, 2.2, 0.0, 0, "ON"},
            {Surface::kLeftConsole, Kind::kText, -30.0, -526.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kKnob, -104.0, -548.0, 20.0, 40.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -104.0, -533.0, 0.0, 2.4, 0.0, 0, "JTIDS"},
            {Surface::kLeftConsole, Kind::kButton, -44.0, -548.0, 12.0, 0.0, 0.0, 0x8C9092, ""},
            {Surface::kLeftConsole, Kind::kText, -44.0, -536.0, 0.0, 2.4, 0.0, 0, "CC RESET"},
            // Outer row: trim and brakes, fuel, radios and identification, ground power.
            {Surface::kLeftConsole, Kind::kPlate, -202.0, -47.0, 148.0, 84.0, 0.0, kBluePlate, ""},
            {Surface::kLeftConsole, Kind::kText, -202.0, -85.0, 0.0, 2.8, 0.0, 0, "MISC"},
            {Surface::kLeftConsole, Kind::kToggle, -262.0, -34.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -262.0, -16.5, 0.0, 2.6, 0.0, 0, "ROLL RATIO"},
            {Surface::kLeftConsole, Kind::kText, -262.0, -22.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kText, -262.0, -46.5, 0.0, 2.2, 0.0, 0, "EMERG"},
            {Surface::kLeftConsole, Kind::kToggle, -228.0, -34.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -228.0, -16.5, 0.0, 2.6, 0.0, 0, "L INLET"},
            {Surface::kLeftConsole, Kind::kText, -228.0, -22.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kText, -228.0, -46.5, 0.0, 2.2, 0.0, 0, "EMERG"},
            {Surface::kLeftConsole, Kind::kToggle, -200.0, -34.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -200.0, -16.5, 0.0, 2.6, 0.0, 0, "R INLET"},
            {Surface::kLeftConsole, Kind::kText, -200.0, -22.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kText, -200.0, -46.5, 0.0, 2.2, 0.0, 0, "EMERG"},
            {Surface::kLeftConsole, Kind::kToggle, -166.0, -34.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -166.0, -21.0, 0.0, 2.6, 0.0, 0, "LDG LT"},
            {Surface::kLeftConsole, Kind::kText, -166.0, -46.5, 0.0, 2.2, 0.0, 0, "TAXI LT"},
            {Surface::kLeftConsole, Kind::kToggle, -140.0, -34.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -140.0, -21.0, 0.0, 2.6, 0.0, 0, "ANTI SKID"},
            {Surface::kLeftConsole, Kind::kText, -140.0, -46.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kGuarded, -244.0, -70.0, 17.0, 24.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -222.0, -70.0, 0.0, 2.6, 0.0, 0, "NUC"},
            {Surface::kLeftConsole, Kind::kText, -166.0, -70.0, 0.0, 2.2, 0.0, 0, "PULSER"},
            {Surface::kLeftConsole, Kind::kPlate, -202.0, -140.0, 148.0, 98.0, 0.0, kBluePlate, ""},
            {Surface::kLeftConsole, Kind::kText, -202.0, -185.0, 0.0, 2.8, 0.0, 0, "FUEL"},
            {Surface::kLeftConsole, Kind::kToggle, -258.0, -116.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -258.0, -103.0, 0.0, 2.6, 0.0, 0, "WING"},
            {Surface::kLeftConsole, Kind::kText, -258.0, -128.5, 0.0, 2.2, 0.0, 0, "STOP"},
            {Surface::kLeftConsole, Kind::kToggle, -226.0, -116.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -226.0, -103.0, 0.0, 2.6, 0.0, 0, "CTR"},
            {Surface::kLeftConsole, Kind::kText, -226.0, -128.5, 0.0, 2.2, 0.0, 0, "STOP"},
            {Surface::kLeftConsole, Kind::kToggle, -194.0, -116.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -194.0, -103.0, 0.0, 2.6, 0.0, 0, "CONF TANK"},
            {Surface::kLeftConsole, Kind::kText, -194.0, -128.5, 0.0, 2.2, 0.0, 0, "STOP"},
            {Surface::kLeftConsole, Kind::kToggle, -160.0, -116.0, 12.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -160.0, -103.0, 0.0, 2.6, 0.0, 0, "DUMP"},
            {Surface::kLeftConsole, Kind::kText, -160.0, -128.5, 0.0, 2.2, 0.0, 0, "NORM"},
            {Surface::kLeftConsole, Kind::kToggle, -250.0, -156.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -250.0, -143.0, 0.0, 2.6, 0.0, 0, "CFT EMERG"},
            {Surface::kLeftConsole, Kind::kText, -250.0, -168.5, 0.0, 2.2, 0.0, 0, "NORM"},
            {Surface::kLeftConsole, Kind::kToggle, -206.0, -156.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -206.0, -143.0, 0.0, 2.6, 0.0, 0, "EXT TRANS"},
            {Surface::kLeftConsole, Kind::kText, -206.0, -168.5, 0.0, 2.2, 0.0, 0, "WING/CTR"},
            {Surface::kLeftConsole, Kind::kToggle, -156.0, -156.0, 12.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -156.0, -138.5, 0.0, 2.6, 0.0, 0, "SLIPWAY"},
            {Surface::kLeftConsole, Kind::kText, -156.0, -144.5, 0.0, 2.2, 0.0, 0, "OPEN"},
            {Surface::kLeftConsole, Kind::kText, -156.0, -168.5, 0.0, 2.2, 0.0, 0, "CLOSE"},
            {Surface::kLeftConsole, Kind::kPlate, -202.0, -334.0, 148.0, 136.0, 0.0, kBluePlate, ""},
            {Surface::kLeftConsole, Kind::kText, -202.0, -397.0, 0.0, 2.8, 0.0, 0, "RICP"},
            {Surface::kLeftConsole, Kind::kKnob, -250.0, -286.0, 19.0, 20.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -250.0, -272.0, 0.0, 2.4, 0.0, 0, "CAUTION"},
            {Surface::kLeftConsole, Kind::kKnob, -202.0, -286.0, 19.0, 20.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -202.0, -272.0, 0.0, 2.4, 0.0, 0, "ICS"},
            {Surface::kLeftConsole, Kind::kKnob, -154.0, -286.0, 19.0, 20.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -154.0, -272.0, 0.0, 2.4, 0.0, 0, "ILS"},
            {Surface::kLeftConsole, Kind::kToggle, -250.0, -322.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -250.0, -304.5, 0.0, 2.6, 0.0, 0, "CRYPTO"},
            {Surface::kLeftConsole, Kind::kText, -250.0, -310.5, 0.0, 2.2, 0.0, 0, "HOLD"},
            {Surface::kLeftConsole, Kind::kText, -250.0, -334.5, 0.0, 2.2, 0.0, 0, "ZERO"},
            {Surface::kLeftConsole, Kind::kToggle, -202.0, -322.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -202.0, -304.5, 0.0, 2.6, 0.0, 0, "MIC"},
            {Surface::kLeftConsole, Kind::kText, -202.0, -310.5, 0.0, 2.2, 0.0, 0, "ON"},
            {Surface::kLeftConsole, Kind::kText, -202.0, -334.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kButton, -154.0, -322.0, 12.0, 0.0, 0.0, 0x8C9092, ""},
            {Surface::kLeftConsole, Kind::kText, -154.0, -310.0, 0.0, 2.4, 0.0, 0, "TONE SIL"},
            {Surface::kLeftConsole, Kind::kToggle, -262.0, -358.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -262.0, -340.5, 0.0, 2.6, 0.0, 0, "UHF ANT"},
            {Surface::kLeftConsole, Kind::kText, -262.0, -346.5, 0.0, 2.2, 0.0, 0, "UPPER"},
            {Surface::kLeftConsole, Kind::kText, -262.0, -370.5, 0.0, 2.2, 0.0, 0, "LOWER"},
            {Surface::kLeftConsole, Kind::kToggle, -226.0, -358.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -226.0, -340.5, 0.0, 2.6, 0.0, 0, "VHF ANT"},
            {Surface::kLeftConsole, Kind::kText, -226.0, -346.5, 0.0, 2.2, 0.0, 0, "UPPER"},
            {Surface::kLeftConsole, Kind::kText, -226.0, -370.5, 0.0, 2.2, 0.0, 0, "LOWER"},
            {Surface::kLeftConsole, Kind::kToggle, -186.0, -358.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -186.0, -340.5, 0.0, 2.6, 0.0, 0, "TONE"},
            {Surface::kLeftConsole, Kind::kText, -186.0, -346.5, 0.0, 2.2, 0.0, 0, "UHF 1"},
            {Surface::kLeftConsole, Kind::kText, -186.0, -370.5, 0.0, 2.2, 0.0, 0, "UHF 2"},
            {Surface::kLeftConsole, Kind::kToggle, -148.0, -358.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -148.0, -340.5, 0.0, 2.6, 0.0, 0, "CIPHER"},
            {Surface::kLeftConsole, Kind::kText, -148.0, -346.5, 0.0, 2.2, 0.0, 0, "ONLY"},
            {Surface::kLeftConsole, Kind::kText, -148.0, -370.5, 0.0, 2.2, 0.0, 0, "NORM"},
            {Surface::kLeftConsole, Kind::kToggle, -250.0, -384.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -234.0, -384.0, 0.0, 2.4, 0.0, 0, "MODE 4"},
            {Surface::kLeftConsole, Kind::kLamp, -210.0, -384.0, 20.0, 9.0, 0.0, kGreenLamp, "REPLY"},
            {Surface::kLeftConsole, Kind::kToggle, -160.0, -384.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -142.0, -384.0, 0.0, 2.4, 0.0, 0, "MASTER"},
            {Surface::kLeftConsole, Kind::kPlate, -202.0, -578.0, 148.0, 136.0, 0.0, kBluePlate, ""},
            {Surface::kLeftConsole, Kind::kText, -202.0, -640.0, 0.0, 2.8, 0.0, 0, "GND PWR"},
            {Surface::kLeftConsole, Kind::kToggle, -250.0, -538.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -250.0, -520.5, 0.0, 2.6, 0.0, 0, "2"},
            {Surface::kLeftConsole, Kind::kText, -250.0, -526.5, 0.0, 2.2, 0.0, 0, "ON"},
            {Surface::kLeftConsole, Kind::kText, -250.0, -550.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kToggle, -202.0, -538.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -202.0, -520.5, 0.0, 2.6, 0.0, 0, "3"},
            {Surface::kLeftConsole, Kind::kText, -202.0, -526.5, 0.0, 2.2, 0.0, 0, "ON"},
            {Surface::kLeftConsole, Kind::kText, -202.0, -550.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kToggle, -154.0, -538.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -154.0, -520.5, 0.0, 2.6, 0.0, 0, "4"},
            {Surface::kLeftConsole, Kind::kText, -154.0, -526.5, 0.0, 2.2, 0.0, 0, "ON"},
            {Surface::kLeftConsole, Kind::kText, -154.0, -550.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kToggle, -250.0, -578.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -250.0, -560.5, 0.0, 2.6, 0.0, 0, "5"},
            {Surface::kLeftConsole, Kind::kText, -250.0, -566.5, 0.0, 2.2, 0.0, 0, "ON"},
            {Surface::kLeftConsole, Kind::kText, -250.0, -590.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kToggle, -202.0, -578.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -202.0, -560.5, 0.0, 2.6, 0.0, 0, "6"},
            {Surface::kLeftConsole, Kind::kText, -202.0, -566.5, 0.0, 2.2, 0.0, 0, "ON"},
            {Surface::kLeftConsole, Kind::kText, -202.0, -590.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kToggle, -154.0, -578.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -154.0, -560.5, 0.0, 2.6, 0.0, 0, "7"},
            {Surface::kLeftConsole, Kind::kText, -154.0, -566.5, 0.0, 2.2, 0.0, 0, "ON"},
            {Surface::kLeftConsole, Kind::kText, -154.0, -590.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kToggle, -202.0, -618.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -202.0, -600.5, 0.0, 2.6, 0.0, 0, "1"},
            {Surface::kLeftConsole, Kind::kText, -202.0, -606.5, 0.0, 2.2, 0.0, 0, "A ON"},
            {Surface::kLeftConsole, Kind::kText, -202.0, -630.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            // Right console, inner row: oxygen and engines.
            {Surface::kRightConsole, Kind::kPlate, 74.0, -46.0, 128.0, 84.0, 0.0, kBluePlate, ""},
            {Surface::kRightConsole, Kind::kColumnText, 16.0, -44.0, 0.0, 2.8, 0.0, 0, "OXYGEN"},
            {Surface::kRightConsole, Kind::kText, 44.0, -20.0, 0.0, 2.4, 0.0, 0, "FLOW"},
            {Surface::kRightConsole, Kind::kWindow, 44.0, -30.0, 18.0, 9.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 44.0, -50.0, 0.0, 2.2, 0.0, 0, "EMERGENCY"},
            {Surface::kRightConsole, Kind::kLever, 44.0, -65.0, 9.0, 22.0, 0.0, 0xB8501C, ""},
            {Surface::kRightConsole, Kind::kText, 44.0, -81.0, 0.0, 2.2, 0.0, 0, "TEST MASK"},
            {Surface::kRightConsole, Kind::kText, 80.0, -50.0, 0.0, 2.2, 0.0, 0, "100%"},
            {Surface::kRightConsole, Kind::kLever, 80.0, -65.0, 9.0, 22.0, 0.0, 0xA8AAAC, ""},
            {Surface::kRightConsole, Kind::kText, 80.0, -81.0, 0.0, 2.2, 0.0, 0, "NORM"},
            {Surface::kRightConsole, Kind::kText, 116.0, -50.0, 0.0, 2.2, 0.0, 0, "PBG  ON"},
            {Surface::kRightConsole, Kind::kLever, 116.0, -65.0, 9.0, 22.0, 0.0, 0x3A5A40, ""},
            {Surface::kRightConsole, Kind::kText, 116.0, -81.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kPlate, 74.0, -142.0, 128.0, 104.0, 0.0, kBluePlate, ""},
            {Surface::kRightConsole, Kind::kText, 74.0, -190.0, 0.0, 2.8, 0.0, 0, "ENGINE"},
            {Surface::kRightConsole, Kind::kText, 38.0, -95.0, 0.0, 2.4, 0.0, 0, "L  GEN  R"},
            {Surface::kRightConsole, Kind::kToggle, 28.0, -108.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kToggle, 48.0, -108.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 38.0, -121.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kToggle, 76.0, -110.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 76.0, -98.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kRightConsole, Kind::kText, 76.0, -122.5, 0.0, 2.2, 0.0, 0, "ISOLATE"},
            {Surface::kRightConsole, Kind::kText, 76.0, -94.0, 0.0, 2.2, 0.0, 0, "EMERG GEN"},
            {Surface::kRightConsole, Kind::kText, 113.0, -95.0, 0.0, 2.2, 0.0, 0, "L ENG CONTR R"},
            {Surface::kRightConsole, Kind::kToggle, 104.0, -108.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kToggle, 124.0, -108.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 114.0, -121.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kGuarded, 32.0, -152.0, 17.0, 30.0, 0.0, 0x3A5A40, ""},
            {Surface::kRightConsole, Kind::kText, 32.0, -172.0, 0.0, 2.4, 0.0, 0, "L MASTER"},
            {Surface::kRightConsole, Kind::kGuarded, 120.0, -152.0, 17.0, 30.0, 0.0, 0x3A5A40, ""},
            {Surface::kRightConsole, Kind::kText, 120.0, -172.0, 0.0, 2.4, 0.0, 0, "R MASTER"},
            {Surface::kRightConsole, Kind::kToggle, 62.0, -150.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 62.0, -132.5, 0.0, 2.6, 0.0, 0, "EXT PWR"},
            {Surface::kRightConsole, Kind::kText, 62.0, -138.5, 0.0, 2.2, 0.0, 0, "RESET"},
            {Surface::kRightConsole, Kind::kText, 62.0, -162.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kToggle, 92.0, -150.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 92.0, -132.5, 0.0, 2.6, 0.0, 0, "STARTER"},
            {Surface::kRightConsole, Kind::kText, 92.0, -138.5, 0.0, 2.2, 0.0, 0, "ON"},
            {Surface::kRightConsole, Kind::kText, 92.0, -162.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kLamp, 77.0, -174.0, 20.0, 9.0, 0.0, kGreenLamp, "READY"},
            // Outer row: air, and the lights inside.
            {Surface::kRightConsole, Kind::kPlate, 208.0, -46.0, 136.0, 84.0, 0.0, kBluePlate, ""},
            {Surface::kRightConsole, Kind::kColumnText, 147.0, -44.0, 0.0, 2.8, 0.0, 0, "ECS"},
            {Surface::kRightConsole, Kind::kLamp, 176.0, -22.0, 18.0, 12.0, 0.0, kGreenLamp, "OXY|TEST"},
            {Surface::kRightConsole, Kind::kToggle, 232.0, -26.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 232.0, -14.5, 0.0, 2.2, 0.0, 0, "HOT"},
            {Surface::kRightConsole, Kind::kText, 232.0, -38.5, 0.0, 2.2, 0.0, 0, "COLD"},
            {Surface::kRightConsole, Kind::kText, 250.0, -26.0, 0.0, 2.2, 0.0, 0, "ANTI FOG"},
            {Surface::kRightConsole, Kind::kToggle, 170.0, -68.0, 12.0, -1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 170.0, -55.0, 0.0, 2.6, 0.0, 0, "WINDSHIELD"},
            {Surface::kRightConsole, Kind::kText, 170.0, -80.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kToggle, 208.0, -68.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 208.0, -55.0, 0.0, 2.6, 0.0, 0, "PITOT"},
            {Surface::kRightConsole, Kind::kText, 208.0, -80.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kToggle, 246.0, -68.0, 12.0, -1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 246.0, -55.0, 0.0, 2.6, 0.0, 0, "ENG HEAT"},
            {Surface::kRightConsole, Kind::kText, 246.0, -80.5, 0.0, 2.2, 0.0, 0, "TEST"},
            {Surface::kRightConsole, Kind::kPlate, 208.0, -130.0, 136.0, 80.0, 0.0, kBluePlate, ""},
            {Surface::kRightConsole, Kind::kText, 208.0, -166.0, 0.0, 2.8, 0.0, 0, "AIR COND"},
            {Surface::kRightConsole, Kind::kToggle, 176.0, -108.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 176.0, -96.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kRightConsole, Kind::kText, 176.0, -120.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 160.0, -108.0, 0.0, 2.2, 0.0, 0, "MAN"},
            {Surface::kRightConsole, Kind::kToggle, 240.0, -108.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 240.0, -96.5, 0.0, 2.2, 0.0, 0, "MAX"},
            {Surface::kRightConsole, Kind::kText, 240.0, -120.5, 0.0, 2.2, 0.0, 0, "MIN"},
            {Surface::kRightConsole, Kind::kText, 256.0, -108.0, 0.0, 2.2, 0.0, 0, "NORM"},
            {Surface::kRightConsole, Kind::kKnob, 176.0, -144.0, 20.0, -20.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 160.0, -155.0, 0.0, 2.2, 0.0, 0, "COLD"},
            {Surface::kRightConsole, Kind::kText, 192.0, -155.0, 0.0, 2.2, 0.0, 0, "HOT"},
            {Surface::kRightConsole, Kind::kKnob, 240.0, -144.0, 20.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 224.0, -136.0, 0.0, 2.2, 0.0, 0, "L ENG"},
            {Surface::kRightConsole, Kind::kText, 257.0, -136.0, 0.0, 2.2, 0.0, 0, "R ENG"},
            {Surface::kRightConsole, Kind::kText, 240.0, -131.0, 0.0, 2.2, 0.0, 0, "BOTH"},
            {Surface::kRightConsole, Kind::kText, 240.0, -157.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kPlate, 208.0, -264.0, 136.0, 180.0, 0.0, kBluePlate, ""},
            {Surface::kRightConsole, Kind::kText, 208.0, -350.0, 0.0, 2.8, 0.0, 0, "INTERIOR LT"},
            {Surface::kRightConsole, Kind::kKnob, 176.0, -200.0, 19.0, 60.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 176.0, -186.0, 0.0, 2.4, 0.0, 0, "CONSOLE"},
            {Surface::kRightConsole, Kind::kText, 163.0, -213.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 189.0, -213.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kRightConsole, Kind::kKnob, 240.0, -200.0, 19.0, 60.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 240.0, -186.0, 0.0, 2.4, 0.0, 0, "INST PNL"},
            {Surface::kRightConsole, Kind::kText, 227.0, -213.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 253.0, -213.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kRightConsole, Kind::kKnob, 208.0, -240.0, 19.0, 40.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 208.0, -226.0, 0.0, 2.4, 0.0, 0, "UFC"},
            {Surface::kRightConsole, Kind::kText, 195.0, -253.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 221.0, -253.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kRightConsole, Kind::kKnob, 176.0, -280.0, 19.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 176.0, -266.0, 0.0, 2.4, 0.0, 0, "CHART LT"},
            {Surface::kRightConsole, Kind::kText, 163.0, -293.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 189.0, -293.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kRightConsole, Kind::kKnob, 176.0, -322.0, 19.0, 50.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 176.0, -308.0, 0.0, 2.4, 0.0, 0, "WARN CAUT"},
            {Surface::kRightConsole, Kind::kText, 163.0, -335.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 189.0, -335.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kRightConsole, Kind::kKnob, 240.0, -322.0, 19.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 240.0, -308.0, 0.0, 2.4, 0.0, 0, "STORM FLOOD"},
            {Surface::kRightConsole, Kind::kText, 227.0, -335.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 253.0, -335.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kRightConsole, Kind::kToggle, 164.0, -240.0, 12.0, -1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 164.0, -222.5, 0.0, 2.6, 0.0, 0, "LT TEST"},
            {Surface::kRightConsole, Kind::kText, 164.0, -228.5, 0.0, 2.2, 0.0, 0, "ON"},
            {Surface::kRightConsole, Kind::kText, 164.0, -252.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kToggle, 252.0, -240.0, 12.0, -1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 252.0, -222.5, 0.0, 2.6, 0.0, 0, "STBY COMP"},
            {Surface::kRightConsole, Kind::kText, 252.0, -228.5, 0.0, 2.2, 0.0, 0, "ON"},
            {Surface::kRightConsole, Kind::kText, 252.0, -252.5, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kToggle, 240.0, -280.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 240.0, -262.5, 0.0, 2.6, 0.0, 0, "DISPLAY"},
            {Surface::kRightConsole, Kind::kText, 240.0, -268.5, 0.0, 2.2, 0.0, 0, "DAY"},
            {Surface::kRightConsole, Kind::kText, 240.0, -292.5, 0.0, 2.2, 0.0, 0, "NIGHT"},
        });
        made.items.insert(made.items.end(), others.begin(), others.end());
        return made;
    }();
    return all;
}

/// That of the F-16C, a little lower. Around the eye of its pilot.
HudGlass glass() {
    HudGlass glass = hud_glass();
    glass.center = {0.0, 1.198, -3.42};
    return glass;
}

core::MeshData structure() {
    SolidBuilder solid;
    add_f15_structure(solid, glass());
    for (const CockpitItem& item : all_items().items) {
        add_static_item(solid, f15_surface(item.surface), item);
    }
    return moved(solid.take(), kToF15);
}

core::MeshData canopy() {
    SolidBuilder solid;
    add_f15_canopy(solid);
    return moved(solid.take(), kToF15);
}

core::MeshData part(CockpitPart part) {
    return moved(f15_part(part), kToF15);
}

PartPose pose(CockpitPart part, const CockpitReadings& readings, double local_time_h) {
    return moved(f15_part_pose(part, readings, local_time_h), kToF15);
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
        HudGlass placed = glass();
        placed.center += kEyeBodyM - kPilotEyeBodyM;
        return CockpitDesign{
            .eye_body_m = kEyeBodyM,
            .hud = placed,
            .items = all_items().items,
            .body_from_surface = f15_body_from_surface,
            .body_from_gear_hinge = kToF15 * f15_gear_hinge(),
            .parts = kParts,
            .structure = structure,
            .canopy = canopy,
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

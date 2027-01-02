#include "game/cockpit_design.h"
#include "game/cockpit_f18c_shapes.h"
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

// Which switch is where is read from the pictures in the guide of a simulator: docs/reference/F18C.md.
// Everything is built around the eye of the F-16C's pilot, and kToF18 moves it.

constexpr glm::dvec3 kEyeBodyM{0.0, 1.24, -4.80};
const glm::dmat4 kToF18 = glm::translate(glm::dmat4(1.0), kEyeBodyM - kPilotEyeBodyM);

glm::dmat4 f18_body_from_surface(Surface surface) {
    return kToF18 * f18_surface(surface);
}

constexpr double kInchMm = 25.4;
constexpr glm::dvec2 kScreenMm{5 * kInchMm, 5 * kInchMm};
constexpr glm::uvec2 kSheetPx{640, 704};
constexpr GlassDisplay dial(const RoundInstrument& at, glm::uvec2 sheet_from, unsigned int size_px,
                            GlassPage page) {
    return {Surface::kMain, at.middle_mm,       {2.0 * at.radius_mm, 2.0 * at.radius_mm},
            sheet_from,     {size_px, size_px}, page,
            false};
}
constexpr std::array<GlassDisplay, 9> kDisplays{{
    // Two digital display indicators and the colour display between the knees, 5 by 5 inches.
    {Surface::kMain, {-176.0, -156.0}, kScreenMm, {0, 0}, {320, 320}, GlassPage::kStores, true},
    {Surface::kMain, {176.0, -156.0}, kScreenMm, {320, 0}, {320, 320}, GlassPage::kAttitude, true},
    {Surface::kPedestal, {0.0, -112.0}, kScreenMm, {0, 320}, {320, 320}, GlassPage::kSituation, true},
    // Engine and fuel digits, and the round standby instruments.
    {Surface::kMain, {-176.0, -287.0}, {132.0, 78.0}, {320, 320}, {270, 160}, GlassPage::kEngineFuel, false},
    dial(kF18Standby[0], {320, 482}, 100, GlassPage::kAttitudeDial),
    dial(kF18Standby[1], {420, 482}, 100, GlassPage::kRadarWarningDial),
    dial(kF18Standby[2], {320, 584}, 88, GlassPage::kAirspeedDial),
    dial(kF18Standby[3], {410, 584}, 88, GlassPage::kAltitudeDial),
    dial(kF18Standby[4], {500, 584}, 88, GlassPage::kClimbDial),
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
        constexpr std::uint32_t kPaleKnob = 0x9EA2A4;
        constexpr std::uint32_t kGreenText = 0x40C070;
        const std::array others = std::to_array<CockpitItem>({
            // Up-front control: scratch pad, five options with their windows, and the keypad.
            {Surface::kIcp, Kind::kPlate, 0.0, -70.0, 174.0, 126.0, 0.0, 1, ""},
            {Surface::kIcp, Kind::kCounter, -28.0, -29.0, 62.0, 13.0, 0.0, kGreenText, ""},
            {Surface::kIcp, Kind::kButton, 12.0, -29.0, 9.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kIcp, Kind::kCounter, 42.0, -29.0, 44.0, 13.0, 0.0, kGreenText, ""},
            {Surface::kIcp, Kind::kButton, 12.0, -47.0, 9.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kIcp, Kind::kCounter, 42.0, -47.0, 44.0, 13.0, 0.0, kGreenText, "TCN"},
            {Surface::kIcp, Kind::kButton, 12.0, -65.0, 9.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kIcp, Kind::kCounter, 42.0, -65.0, 44.0, 13.0, 0.0, kGreenText, "ILS"},
            {Surface::kIcp, Kind::kButton, 12.0, -83.0, 9.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kIcp, Kind::kCounter, 42.0, -83.0, 44.0, 13.0, 0.0, kGreenText, ""},
            {Surface::kIcp, Kind::kButton, 12.0, -101.0, 9.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kIcp, Kind::kCounter, 42.0, -101.0, 44.0, 13.0, 0.0, kGreenText, ""},
            {Surface::kIcp, Kind::kLegendKey, -48.0, -51.0, 15.0, 14.0, 0.0, 0, "1"},
            {Surface::kIcp, Kind::kLegendKey, -30.0, -51.0, 15.0, 14.0, 0.0, 0, "2"},
            {Surface::kIcp, Kind::kLegendKey, -12.0, -51.0, 15.0, 14.0, 0.0, 0, "3"},
            {Surface::kIcp, Kind::kLegendKey, -48.0, -68.0, 15.0, 14.0, 0.0, 0, "4"},
            {Surface::kIcp, Kind::kLegendKey, -30.0, -68.0, 15.0, 14.0, 0.0, 0, "5"},
            {Surface::kIcp, Kind::kLegendKey, -12.0, -68.0, 15.0, 14.0, 0.0, 0, "6"},
            {Surface::kIcp, Kind::kLegendKey, -48.0, -85.0, 15.0, 14.0, 0.0, 0, "7"},
            {Surface::kIcp, Kind::kLegendKey, -30.0, -85.0, 15.0, 14.0, 0.0, 0, "8"},
            {Surface::kIcp, Kind::kLegendKey, -12.0, -85.0, 15.0, 14.0, 0.0, 0, "9"},
            {Surface::kIcp, Kind::kLegendKey, -48.0, -102.0, 15.0, 14.0, 0.0, 0, "CLR"},
            {Surface::kIcp, Kind::kLegendKey, -30.0, -102.0, 15.0, 14.0, 0.0, 0, "0"},
            {Surface::kIcp, Kind::kLegendKey, -12.0, -102.0, 15.0, 14.0, 0.0, 0, "ENT"},
            {Surface::kIcp, Kind::kButton, -72.0, -29.0, 9.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kIcp, Kind::kText, -72.0, -20.0, 0.0, 2.6, 0.0, 0, "I/P"},
            {Surface::kIcp, Kind::kText, -72.0, -41.0, 0.0, 2.6, 0.0, 0, "ADF"},
            {Surface::kIcp, Kind::kToggle, -73.0, -51.0, 11.0, 0.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, -64.0, -47.0, 0.0, 2.2, 0.0, 0, "1"},
            {Surface::kIcp, Kind::kText, -64.0, -55.0, 0.0, 2.2, 0.0, 0, "2"},
            {Surface::kIcp, Kind::kKnob, -73.0, -74.0, 15.0, 40.0, 0.0, kPaleKnob, ""},
            {Surface::kIcp, Kind::kText, -73.0, -62.5, 0.0, 2.6, 0.0, 0, "VOL"},
            {Surface::kIcp, Kind::kText, -73.0, -85.5, 0.0, 2.4, 0.0, 0, "COMM 1"},
            {Surface::kIcp, Kind::kCounter, -73.0, -101.0, 15.0, 17.0, 0.0, kGreenText, "1"},
            {Surface::kIcp, Kind::kText, 76.0, -20.0, 0.0, 2.6, 0.0, 0, "BRT"},
            {Surface::kIcp, Kind::kKnob, 76.0, -31.0, 14.0, 60.0, 0.0, kPaleKnob, ""},
            {Surface::kIcp, Kind::kLegendKey, 76.0, -51.0, 13.0, 13.0, 0.0, 0, "EM|CON"},
            {Surface::kIcp, Kind::kKnob, 76.0, -74.0, 15.0, 40.0, 0.0, kPaleKnob, ""},
            {Surface::kIcp, Kind::kText, 76.0, -62.5, 0.0, 2.6, 0.0, 0, "VOL"},
            {Surface::kIcp, Kind::kText, 76.0, -85.5, 0.0, 2.4, 0.0, 0, "COMM 2"},
            {Surface::kIcp, Kind::kCounter, 76.0, -101.0, 15.0, 17.0, 0.0, kGreenText, "1"},
            {Surface::kIcp, Kind::kKnob, -77.0, -124.0, 14.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kIcp, Kind::kKnob, 77.0, -124.0, 14.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kIcp, Kind::kLegendKey, -54.0, -122.0, 14.0, 11.0, 0.0, 0, "A/P"},
            {Surface::kIcp, Kind::kLegendKey, -38.0, -122.0, 14.0, 11.0, 0.0, 0, "IFF"},
            {Surface::kIcp, Kind::kLegendKey, -22.0, -122.0, 14.0, 11.0, 0.0, 0, "TCN"},
            {Surface::kIcp, Kind::kLegendKey, -6.0, -122.0, 14.0, 11.0, 0.0, 0, "ILS"},
            {Surface::kIcp, Kind::kLegendKey, 10.0, -122.0, 14.0, 11.0, 0.0, 0, "D/L"},
            {Surface::kIcp, Kind::kLegendKey, 26.0, -122.0, 14.0, 11.0, 0.0, 0, "BCN"},
            {Surface::kIcp, Kind::kLegendKey, 42.0, -122.0, 14.0, 11.0, 0.0, 0, "ON|OFF"},
            // Below it the head-up display and its symbols.
            {Surface::kMain, Kind::kPlate, 0.0, -172.0, 150.0, 54.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kText, -62.0, -151.0, 0.0, 2.2, 0.0, 0, "NORM"},
            {Surface::kMain, Kind::kToggle, -62.0, -160.0, 11.0, 1.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, -62.0, -169.5, 0.0, 2.2, 0.0, 0, "REJ"},
            {Surface::kMain, Kind::kKnob, -38.0, -160.0, 16.0, 40.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, -25.0, -151.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kMain, Kind::kToggle, -14.0, -160.0, 11.0, 1.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, -14.0, -169.5, 0.0, 2.2, 0.0, 0, "NIGHT"},
            {Surface::kMain, Kind::kText, -7.0, -151.0, 0.0, 2.2, 0.0, 0, "DAY"},
            {Surface::kMain, Kind::kKnob, 10.0, -160.0, 14.0, 30.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, 14.0, -149.5, 0.0, 2.2, 0.0, 0, "BLK LVL"},
            {Surface::kMain, Kind::kToggle, 34.0, -160.0, 11.0, 0.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, 34.0, -149.5, 0.0, 2.2, 0.0, 0, "W/B VID"},
            {Surface::kMain, Kind::kKnob, 60.0, -160.0, 17.0, 10.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, 60.0, -148.5, 0.0, 2.2, 0.0, 0, "BAL"},
            {Surface::kMain, Kind::kKnob, -34.0, -184.0, 15.0, -40.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, -50.0, -184.0, 0.0, 2.2, 0.0, 0, "AOA"},
            {Surface::kMain, Kind::kToggle, -10.0, -184.0, 11.0, 1.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, -10.0, -175.0, 0.0, 2.2, 0.0, 0, "ALT"},
            {Surface::kMain, Kind::kText, 0.0, -180.0, 0.0, 2.0, 0.0, 0, "BARO"},
            {Surface::kMain, Kind::kText, 0.0, -188.0, 0.0, 2.0, 0.0, 0, "RDR"},
            {Surface::kMain, Kind::kToggle, 17.0, -184.0, 11.0, 0.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, 17.0, -175.0, 0.0, 2.2, 0.0, 0, "ATT"},
            {Surface::kMain, Kind::kText, 28.0, -179.0, 0.0, 2.0, 0.0, 0, "INS"},
            {Surface::kMain, Kind::kText, 28.0, -184.0, 0.0, 2.0, 0.0, 0, "AUTO"},
            {Surface::kMain, Kind::kText, 28.0, -189.0, 0.0, 2.0, 0.0, 0, "STBY"},
            // Corners of the displays: brightness and contrast.
            {Surface::kMain, Kind::kKnob, -255.0, -235.0, 14.0, 20.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kKnob, -97.0, -235.0, 14.0, -20.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kKnob, -200.0, -61.0, 12.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, -214.0, -57.0, 0.0, 2.0, 0.0, 0, "NIGHT"},
            {Surface::kMain, Kind::kText, -186.0, -57.0, 0.0, 2.0, 0.0, 0, "DAY"},
            {Surface::kMain, Kind::kKnob, 97.0, -235.0, 14.0, 20.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kKnob, 255.0, -235.0, 14.0, -20.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kKnob, 200.0, -61.0, 12.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, 214.0, -57.0, 0.0, 2.0, 0.0, 0, "NIGHT"},
            {Surface::kMain, Kind::kText, 186.0, -57.0, 0.0, 2.0, 0.0, 0, "DAY"},
            // Lights over the displays.
            {Surface::kMain, Kind::kLamp, -190.0, -40.0, 24.0, 18.0, 0.0, kRedLamp, "FIRE"},
            {Surface::kMain, Kind::kLamp, -162.0, -38.0, 24.0, 18.0, 0.0, kAmberLamp, "MASTER|CAUTION"},
            {Surface::kMain, Kind::kLamp, -136.0, -17.0, 21.0, 8.0, 0.0, kGreenLamp, "GO"},
            {Surface::kMain, Kind::kLamp, -136.0, -27.2, 21.0, 8.0, 0.0, kRedLamp, "L BLEED"},
            {Surface::kMain, Kind::kLamp, -136.0, -37.4, 21.0, 8.0, 0.0, kGreenLamp, "SPD BRK"},
            {Surface::kMain, Kind::kLamp, -136.0, -47.6, 21.0, 8.0, 0.0, kRedLamp, "L BAR"},
            {Surface::kMain, Kind::kLamp, -136.0, -57.8, 21.0, 8.0, 0.0, kGreenLamp, "REC"},
            {Surface::kMain, Kind::kLamp, -112.0, -17.0, 21.0, 8.0, 0.0, kAmberLamp, "NO GO"},
            {Surface::kMain, Kind::kLamp, -112.0, -27.2, 21.0, 8.0, 0.0, kRedLamp, "R BLEED"},
            {Surface::kMain, Kind::kLamp, -112.0, -37.4, 21.0, 8.0, 0.0, kAmberLamp, "STBY"},
            {Surface::kMain, Kind::kLamp, -112.0, -47.6, 21.0, 8.0, 0.0, kGreenLamp, "L BAR"},
            {Surface::kMain, Kind::kLamp, -112.0, -57.8, 21.0, 8.0, 0.0, kGreenLamp, "XMIT"},
            {Surface::kMain, Kind::kLamp, 190.0, -40.0, 24.0, 18.0, 0.0, kRedLamp, "FIRE"},
            {Surface::kMain, Kind::kLamp, 162.0, -38.0, 24.0, 18.0, 0.0, kRedLamp, "APU|FIRE"},
            {Surface::kMain, Kind::kLamp, 112.0, -17.0, 21.0, 8.0, 0.0, kGreenLamp, "RCDR ON"},
            {Surface::kMain, Kind::kLamp, 112.0, -27.2, 21.0, 8.0, 0.0, kRedLamp, "SAM"},
            {Surface::kMain, Kind::kLamp, 112.0, -37.4, 21.0, 8.0, 0.0, kRedLamp, "AAA"},
            {Surface::kMain, Kind::kLamp, 112.0, -47.6, 21.0, 8.0, 0.0, kAmberLamp, "SPARE"},
            {Surface::kMain, Kind::kLamp, 112.0, -57.8, 21.0, 8.0, 0.0, kAmberLamp, "SPARE"},
            {Surface::kMain, Kind::kLamp, 136.0, -17.0, 21.0, 8.0, 0.0, kGreenLamp, "DISP"},
            {Surface::kMain, Kind::kLamp, 136.0, -27.2, 21.0, 8.0, 0.0, kRedLamp, "AI"},
            {Surface::kMain, Kind::kLamp, 136.0, -37.4, 21.0, 8.0, 0.0, kRedLamp, "CW"},
            {Surface::kMain, Kind::kLamp, 136.0, -47.6, 21.0, 8.0, 0.0, kAmberLamp, "SPARE"},
            {Surface::kMain, Kind::kLamp, 136.0, -57.8, 21.0, 8.0, 0.0, kAmberLamp, "SPARE"},
            // Left of the left display: what the weapons are for.
            {Surface::kMain, Kind::kHazard, -292.0, -128.0, 46.0, 20.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kLegendButton, -304.0, -128.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, -283.0, -125.0, 0.0, 3.4, 0.0, 0, "FIRE"},
            {Surface::kMain, Kind::kText, -283.0, -131.0, 0.0, 3.4, 0.0, 0, "EXTGH"},
            {Surface::kMain, Kind::kPlate, -292.0, -178.0, 46.0, 78.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kLegendKey, -299.0, -148.0, 18.0, 10.0, 0.0, 0, "A/A"},
            {Surface::kMain, Kind::kLegendKey, -299.0, -161.0, 18.0, 10.0, 0.0, 0, "A/G"},
            {Surface::kMain, Kind::kText, -299.0, -174.0, 0.0, 3.0, 0.0, 0, "ARM"},
            {Surface::kMain, Kind::kToggle, -299.0, -187.0, 14.0, -1.0, 0.0, 0, "", true},
            {Surface::kMain, Kind::kText, -299.0, -201.0, 0.0, 3.0, 0.0, 0, "SAFE"},
            {Surface::kMain, Kind::kColumnText, -277.0, -182.0, 0.0, 3.2, 0.0, 0, "MASTER"},
            {Surface::kMain, Kind::kText, -290.0, -211.5, 0.0, 3.2, 0.0, 0, "EMERG JETT"},
            {Surface::kMain, Kind::kLegendButton, -290.0, -238.0, 31.0, 0.0, 0.0, 0, "PUSH TO|JETT"},
            // Right of the right one: cooling, the helmet, and recovery from a spin.
            {Surface::kMain, Kind::kPlate, 292.0, -166.0, 46.0, 100.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kText, 290.0, -123.0, 0.0, 3.0, 0.0, 0, "IR COOL"},
            {Surface::kMain, Kind::kToggle, 290.0, -137.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, 303.0, -132.0, 0.0, 2.0, 0.0, 0, "ORIDE"},
            {Surface::kMain, Kind::kText, 303.0, -137.0, 0.0, 2.0, 0.0, 0, "NORM"},
            {Surface::kMain, Kind::kText, 290.0, -149.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kMain, Kind::kText, 290.0, -157.0, 0.0, 3.0, 0.0, 0, "HMD"},
            {Surface::kMain, Kind::kKnob, 290.0, -170.0, 17.0, -50.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, 277.0, -182.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kMain, Kind::kText, 304.0, -182.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kMain, Kind::kText, 290.0, -190.0, 0.0, 3.0, 0.0, 0, "SPIN"},
            {Surface::kMain, Kind::kHazard, 290.0, -218.0, 38.0, 42.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kPlate, 283.0, -218.0, 15.0, 36.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kToggle, 283.0, -218.0, 11.0, -1.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, 283.0, -204.0, 0.0, 2.2, 0.0, 0, "RCVY"},
            {Surface::kMain, Kind::kText, 283.0, -232.0, 0.0, 2.2, 0.0, 0, "NORM"},
            // Which station to jettison, and gear and flaps.
            {Surface::kMain, Kind::kPlate, -279.0, -298.0, 46.0, 104.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kText, -279.0, -252.0, 0.0, 2.4, 0.0, 0, "JETT STATION"},
            {Surface::kMain, Kind::kText, -279.0, -256.5, 0.0, 2.4, 0.0, 0, "SELECT"},
            {Surface::kMain, Kind::kLegendKey, -279.0, -264.0, 17.0, 9.0, 0.0, 0, "CTR"},
            {Surface::kMain, Kind::kLegendKey, -289.0, -277.0, 17.0, 9.0, 0.0, 0, "LI"},
            {Surface::kMain, Kind::kLegendKey, -289.0, -290.0, 17.0, 9.0, 0.0, 0, "LO"},
            {Surface::kMain, Kind::kLegendKey, -269.0, -277.0, 17.0, 9.0, 0.0, 0, "RI"},
            {Surface::kMain, Kind::kLegendKey, -269.0, -290.0, 17.0, 9.0, 0.0, 0, "RO"},
            {Surface::kMain, Kind::kLamp, -289.0, -331.0, 18.0, 8.0, 0.0, kGreenLamp, "HALF"},
            {Surface::kMain, Kind::kLamp, -269.0, -331.0, 18.0, 8.0, 0.0, kGreenLamp, "FULL"},
            {Surface::kMain, Kind::kLamp, -279.0, -341.0, 18.0, 8.0, 0.0, kAmberLamp, "FLAPS"},
            // Engines and fuel, with the switches of the recorder below.
            {Surface::kMain, Kind::kPlate, -176.0, -298.0, 154.0, 104.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kText, -242.0, -332.0, 0.0, 2.2, 0.0, 0, "IFEI"},
            {Surface::kMain, Kind::kKnob, -242.0, -341.0, 11.0, 40.0, 0.0, kPaleKnob, ""},
            {Surface::kMain, Kind::kText, -176.0, -331.5, 0.0, 2.4, 0.0, 0, "VIDEO RECORD"},
            {Surface::kMain, Kind::kToggle, -214.0, -341.0, 11.0, 0.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, -201.0, -338.0, 0.0, 2.2, 0.0, 0, "HMD"},
            {Surface::kMain, Kind::kText, -201.0, -343.5, 0.0, 2.2, 0.0, 0, "LDDI"},
            {Surface::kMain, Kind::kToggle, -174.0, -341.0, 11.0, 0.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, -161.0, -338.0, 0.0, 2.2, 0.0, 0, "HUD"},
            {Surface::kMain, Kind::kText, -161.0, -343.5, 0.0, 2.2, 0.0, 0, "LDIR"},
            {Surface::kMain, Kind::kToggle, -130.0, -341.0, 11.0, 0.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, -117.0, -338.0, 0.0, 2.2, 0.0, 0, "MAN"},
            {Surface::kMain, Kind::kText, -117.0, -343.5, 0.0, 2.2, 0.0, 0, "AUTO"},
            // The display between the knees.
            {Surface::kPedestal, Kind::kPlate, 0.0, -20.0, 160.0, 22.0, 0.0, 1, ""},
            {Surface::kPedestal, Kind::kText, -70.0, -12.5, 0.0, 2.2, 0.0, 0, "HDG"},
            {Surface::kPedestal, Kind::kToggle, -70.0, -21.0, 11.0, 0.0, 90.0, 0, ""},
            {Surface::kPedestal, Kind::kKnob, 0.0, -20.0, 12.0, 20.0, 0.0, kPaleKnob, ""},
            {Surface::kPedestal, Kind::kText, -18.0, -20.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kPedestal, Kind::kText, 18.0, -20.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kPedestal, Kind::kText, 70.0, -12.5, 0.0, 2.2, 0.0, 0, "CRS"},
            {Surface::kPedestal, Kind::kToggle, 70.0, -21.0, 11.0, 0.0, 90.0, 0, ""},
            // At the left knee: gear, and below it flaps, launch bar, lights and brakes.
            {Surface::kLeftAux, Kind::kPlate, -128.0, 260.0, 104.0, 116.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kText, -94.0, 305.0, 0.0, 3.0, 0.0, 0, "LDG"},
            {Surface::kLeftAux, Kind::kText, -94.0, 300.0, 0.0, 3.0, 0.0, 0, "GEAR"},
            {Surface::kLeftAux, Kind::kText, -97.0, 290.0, 0.0, 3.0, 0.0, 0, "UP"},
            {Surface::kLeftAux, Kind::kText, -97.0, 232.0, 0.0, 3.0, 0.0, 0, "DN"},
            {Surface::kLeftAux, Kind::kButton, -160.0, 290.0, 10.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kLeftAux, Kind::kText, -160.0, 280.0, 0.0, 2.2, 0.0, 0, "WARN TONE"},
            {Surface::kLeftAux, Kind::kText, -160.0, 276.0, 0.0, 2.2, 0.0, 0, "SILENCE"},
            {Surface::kLeftAux, Kind::kText, -160.0, 250.0, 0.0, 2.2, 0.0, 0, "DOWN LOCK"},
            {Surface::kLeftAux, Kind::kText, -160.0, 246.0, 0.0, 2.2, 0.0, 0, "ORIDE"},
            {Surface::kLeftAux, Kind::kText, -160.0, 232.0, 0.0, 2.4, 0.0, 0, "EMERG"},
            {Surface::kLeftAux, Kind::kText, -160.0, 227.5, 0.0, 2.2, 0.0, 0, "ROTATE PULL"},
            {Surface::kLeftAux, Kind::kPlate, -98.0, 124.0, 184.0, 140.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kText, -162.0, 186.0, 0.0, 2.6, 0.0, 0, "LAUNCH BAR"},
            {Surface::kLeftAux, Kind::kToggle, -160.0, 172.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -160.0, 158.0, 0.0, 2.4, 0.0, 0, "EXTEND"},
            {Surface::kLeftAux, Kind::kText, -112.0, 186.0, 0.0, 2.6, 0.0, 0, "FLAP"},
            {Surface::kLeftAux, Kind::kToggle, -112.0, 172.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -98.0, 178.0, 0.0, 2.4, 0.0, 0, "AUTO"},
            {Surface::kLeftAux, Kind::kText, -98.0, 172.0, 0.0, 2.4, 0.0, 0, "HALF"},
            {Surface::kLeftAux, Kind::kText, -98.0, 166.0, 0.0, 2.4, 0.0, 0, "FULL"},
            {Surface::kLeftAux, Kind::kText, -50.0, 186.0, 0.0, 2.6, 0.0, 0, "SELECT JETT"},
            {Surface::kLeftAux, Kind::kKnob, -50.0, 152.0, 38.0, 0.0, 0.0, 0xB81818, ""},
            {Surface::kLeftAux, Kind::kText, -50.0, 178.0, 0.0, 2.4, 0.0, 0, "SAFE"},
            {Surface::kLeftAux, Kind::kText, -72.0, 170.0, 0.0, 2.2, 0.0, 0, "L FUS"},
            {Surface::kLeftAux, Kind::kText, -26.0, 170.0, 0.0, 2.2, 0.0, 0, "R FUS"},
            {Surface::kLeftAux, Kind::kText, -22.0, 160.0, 0.0, 2.2, 0.0, 0, "MSL"},
            {Surface::kLeftAux, Kind::kText, -74.0, 163.0, 0.0, 2.2, 0.0, 0, "MSL"},
            {Surface::kLeftAux, Kind::kText, -22.0, 138.0, 0.0, 2.2, 0.0, 0, "RACK"},
            {Surface::kLeftAux, Kind::kText, -52.0, 127.0, 0.0, 2.2, 0.0, 0, "STORES"},
            {Surface::kLeftAux, Kind::kText, -164.0, 146.0, 0.0, 2.4, 0.0, 0, "LDG/TAXI LT"},
            {Surface::kLeftAux, Kind::kToggle, -164.0, 132.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -164.0, 118.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftAux, Kind::kText, -151.0, 137.0, 0.0, 2.4, 0.0, 0, "ON"},
            {Surface::kLeftAux, Kind::kText, -116.0, 148.0, 0.0, 2.4, 0.0, 0, "ANTI SKID"},
            {Surface::kLeftAux, Kind::kToggle, -116.0, 134.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -116.0, 120.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftAux, Kind::kText, -103.0, 139.0, 0.0, 2.4, 0.0, 0, "ON"},
            {Surface::kLeftAux, Kind::kText, -166.0, 104.0, 0.0, 2.2, 0.0, 0, "HOOK BYPASS"},
            {Surface::kLeftAux, Kind::kToggle, -166.0, 90.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -166.0, 76.0, 0.0, 2.4, 0.0, 0, "CARRIER"},
            {Surface::kLeftAux, Kind::kText, -151.0, 97.0, 0.0, 2.2, 0.0, 0, "FIELD"},
            {Surface::kLeftAux, Kind::kHazard, -36.0, 86.0, 48.0, 58.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kPlate, -36.0, 86.0, 40.0, 48.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -36.0, 102.0, 0.0, 3.0, 0.0, 0, "EMERG"},
            {Surface::kLeftAux, Kind::kText, -36.0, 97.0, 0.0, 3.0, 0.0, 0, "BRK"},
            {Surface::kLeftAux, Kind::kText, -36.0, 92.0, 0.0, 3.0, 0.0, 0, "PULL"},
            {Surface::kLeftAux, Kind::kText, -36.0, 80.0, 0.0, 3.0, 0.0, 0, "PARK"},
            {Surface::kLeftAux, Kind::kText, -36.0, 75.0, 0.0, 3.0, 0.0, 0, "BRK"},
            {Surface::kLeftAux, Kind::kText, -36.0, 70.0, 0.0, 3.0, 0.0, 0, "TURN PULL"},
            // At the right knee: hook, wing fold, and lights for faults.
            {Surface::kRightAux, Kind::kPaddle, 84.0, 262.0, 25.0, 56.0, 0.0, 0x8A9096, "HOOK"},
            {Surface::kRightAux, Kind::kPlate, 140.0, 262.0, 72.0, 112.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kText, 140.0, 308.0, 0.0, 3.4, 0.0, 0, "LANDING"},
            {Surface::kRightAux, Kind::kText, 140.0, 300.5, 0.0, 3.4, 0.0, 0, "WHEELS"},
            {Surface::kRightAux, Kind::kText, 140.0, 293.0, 0.0, 3.4, 0.0, 0, "FLAPS"},
            {Surface::kRightAux, Kind::kText, 140.0, 285.5, 0.0, 3.4, 0.0, 0, "HOOK"},
            {Surface::kRightAux, Kind::kText, 140.0, 278.0, 0.0, 3.4, 0.0, 0, "ANTISKID"},
            {Surface::kRightAux, Kind::kText, 140.0, 270.5, 0.0, 3.4, 0.0, 0, "HARNESS"},
            {Surface::kRightAux, Kind::kText, 140.0, 263.0, 0.0, 3.4, 0.0, 0, "DISPENSER"},
            {Surface::kRightAux, Kind::kText, 140.0, 249.0, 0.0, 3.6, 0.0, 0, "WING FOLD"},
            {Surface::kRightAux, Kind::kText, 140.0, 241.5, 0.0, 3.0, 0.0, 0, "PULL TO REL"},
            {Surface::kRightAux, Kind::kText, 140.0, 236.0, 0.0, 3.0, 0.0, 0, "PUSH TO LOCK"},
            {Surface::kRightAux, Kind::kText, 122.0, 216.0, 0.0, 3.0, 0.0, 0, "FOLD"},
            {Surface::kRightAux, Kind::kText, 154.0, 216.0, 0.0, 3.0, 0.0, 0, "HOLD"},
            {Surface::kRightAux, Kind::kLever, 138.0, 192.0, 58.0, 15.0, -10.0, 0x8A9096, ""},
            {Surface::kRightAux, Kind::kPlate, 104.0, 158.0, 42.0, 36.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kText, 104.0, 163.0, 0.0, 3.8, 0.0, 0, "CIRCUIT"},
            {Surface::kRightAux, Kind::kText, 104.0, 154.0, 0.0, 3.8, 0.0, 0, "F/A-18C"},
            {Surface::kRightAux, Kind::kPlate, 158.0, 142.0, 36.0, 62.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kText, 158.0, 166.0, 0.0, 3.0, 0.0, 0, "AV COOL"},
            {Surface::kRightAux, Kind::kText, 158.0, 158.0, 0.0, 2.4, 0.0, 0, "EMERG"},
            {Surface::kRightAux, Kind::kToggle, 158.0, 143.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 158.0, 128.0, 0.0, 2.4, 0.0, 0, "NORM"},
            {Surface::kRightAux, Kind::kPlate, 116.0, 84.0, 104.0, 54.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kLamp, 86.0, 101.0, 28.0, 9.6, 0.0, kAmberLamp, "CK SEAT"},
            {Surface::kRightAux, Kind::kLamp, 116.0, 101.0, 28.0, 9.6, 0.0, kAmberLamp, "APU ACC"},
            {Surface::kRightAux, Kind::kLamp, 146.0, 101.0, 28.0, 9.6, 0.0, kAmberLamp, "BATT SW"},
            {Surface::kRightAux, Kind::kLamp, 86.0, 89.7, 28.0, 9.6, 0.0, kAmberLamp, "FCS HOT"},
            {Surface::kRightAux, Kind::kLamp, 116.0, 89.7, 28.0, 9.6, 0.0, kAmberLamp, "GEN TIE"},
            {Surface::kRightAux, Kind::kLamp, 146.0, 89.7, 28.0, 9.6, 0.0, kAmberLamp, "SPARE"},
            {Surface::kRightAux, Kind::kLamp, 86.0, 78.4, 28.0, 9.6, 0.0, kAmberLamp, "FUEL LO"},
            {Surface::kRightAux, Kind::kLamp, 116.0, 78.4, 28.0, 9.6, 0.0, kAmberLamp, "FCES"},
            {Surface::kRightAux, Kind::kLamp, 146.0, 78.4, 28.0, 9.6, 0.0, kAmberLamp, "SPARE"},
            {Surface::kRightAux, Kind::kLamp, 86.0, 67.1, 28.0, 9.6, 0.0, kAmberLamp, "L GEN"},
            {Surface::kRightAux, Kind::kLamp, 116.0, 67.1, 28.0, 9.6, 0.0, kAmberLamp, "R GEN"},
            {Surface::kRightAux, Kind::kLamp, 146.0, 67.1, 28.0, 9.6, 0.0, kAmberLamp, "SPARE"},
            // Left console beside the throttles: fire test, external power, lights outside.
            {Surface::kLeftConsole, Kind::kPlate, -60.0, -38.0, 90.0, 62.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -60.0, -16.0, 0.0, 3.0, 0.0, 0, "FIRE"},
            {Surface::kLeftConsole, Kind::kToggle, -60.0, -36.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -44.0, -30.0, 0.0, 2.4, 0.0, 0, "TEST A"},
            {Surface::kLeftConsole, Kind::kText, -44.0, -42.0, 0.0, 2.4, 0.0, 0, "TEST B"},
            {Surface::kLeftConsole, Kind::kText, -60.0, -58.0, 0.0, 2.4, 0.0, 0, "BLEED AIR OFF"},
            {Surface::kLeftConsole, Kind::kPlate, -151.0, -108.0, 56.0, 140.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -151.0, -43.0, 0.0, 3.0, 0.0, 0, "GND PWR"},
            {Surface::kLeftConsole, Kind::kToggle, -138.0, -58.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -129.0, -54.0, 0.0, 2.6, 0.0, 0, "1"},
            {Surface::kLeftConsole, Kind::kText, -138.0, -71.0, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kToggle, -164.0, -58.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -155.0, -54.0, 0.0, 2.6, 0.0, 0, "2"},
            {Surface::kLeftConsole, Kind::kText, -164.0, -71.0, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kToggle, -138.0, -86.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -129.0, -82.0, 0.0, 2.6, 0.0, 0, "3"},
            {Surface::kLeftConsole, Kind::kText, -138.0, -99.0, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kToggle, -164.0, -86.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -155.0, -82.0, 0.0, 2.6, 0.0, 0, "4"},
            {Surface::kLeftConsole, Kind::kText, -164.0, -99.0, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kText, -151.0, -112.0, 0.0, 3.0, 0.0, 0, "EXT PWR"},
            {Surface::kLeftConsole, Kind::kToggle, -151.0, -130.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -151.0, -146.0, 0.0, 2.4, 0.0, 0, "RESET"},
            {Surface::kLeftConsole, Kind::kText, -136.0, -130.0, 0.0, 2.2, 0.0, 0, "NORM"},
            {Surface::kLeftConsole, Kind::kText, -165.0, -130.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kPlate, -151.0, -274.0, 56.0, 184.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -151.0, -187.0, 0.0, 3.0, 0.0, 0, "EXT LT"},
            {Surface::kLeftConsole, Kind::kKnob, -154.0, -210.0, 18.0, 60.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -151.0, -226.0, 0.0, 2.4, 0.0, 0, "FORMATION"},
            {Surface::kLeftConsole, Kind::kKnob, -154.0, -252.0, 18.0, 30.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -151.0, -268.0, 0.0, 2.4, 0.0, 0, "POSITION"},
            {Surface::kLeftConsole, Kind::kToggle, -154.0, -292.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -154.0, -308.0, 0.0, 2.4, 0.0, 0, "STROBE"},
            {Surface::kLeftConsole, Kind::kGuarded, -154.0, -338.0, 17.0, 28.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -151.0, -360.0, 0.0, 2.4, 0.0, 0, "GEN TIE"},
            // Behind them fuel, flight controls, volume, ILS and IFF.
            {Surface::kLeftConsole, Kind::kPlate, -89.0, -416.0, 162.0, 80.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -89.0, -381.0, 0.0, 3.0, 0.0, 0, "FUEL"},
            {Surface::kLeftConsole, Kind::kText, -144.0, -392.0, 0.0, 2.4, 0.0, 0, "PROBE"},
            {Surface::kLeftConsole, Kind::kToggle, -144.0, -412.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -144.0, -428.0, 0.0, 2.4, 0.0, 0, "RETRACT"},
            {Surface::kLeftConsole, Kind::kText, -144.0, -433.0, 0.0, 2.2, 0.0, 0, "EMERG EXTD"},
            {Surface::kLeftConsole, Kind::kText, -104.0, -392.0, 0.0, 2.4, 0.0, 0, "WING"},
            {Surface::kLeftConsole, Kind::kToggle, -104.0, -412.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -104.0, -428.0, 0.0, 2.4, 0.0, 0, "NORM"},
            {Surface::kLeftConsole, Kind::kText, -70.0, -392.0, 0.0, 2.4, 0.0, 0, "CTR"},
            {Surface::kLeftConsole, Kind::kToggle, -70.0, -412.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -70.0, -428.0, 0.0, 2.4, 0.0, 0, "NORM"},
            {Surface::kLeftConsole, Kind::kText, -87.0, -440.0, 0.0, 2.6, 0.0, 0, "EXT TANKS"},
            {Surface::kLeftConsole, Kind::kText, -32.0, -392.0, 0.0, 2.4, 0.0, 0, "DUMP ON"},
            {Surface::kLeftConsole, Kind::kToggle, -32.0, -412.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -32.0, -428.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kPlate, -89.0, -493.0, 162.0, 68.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -89.0, -463.0, 0.0, 3.0, 0.0, 0, "FCS"},
            {Surface::kLeftConsole, Kind::kKnob, -142.0, -490.0, 26.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -142.0, -471.0, 0.0, 2.4, 0.0, 0, "RUD TRIM"},
            {Surface::kLeftConsole, Kind::kText, -120.0, -490.0, 0.0, 2.4, 0.0, 0, "R"},
            {Surface::kLeftConsole, Kind::kText, -163.0, -490.0, 0.0, 2.4, 0.0, 0, "L"},
            {Surface::kLeftConsole, Kind::kText, -142.0, -510.0, 0.0, 2.2, 0.0, 0, "PUSH T/O TRIM"},
            {Surface::kLeftConsole, Kind::kGuarded, -88.0, -488.0, 17.0, 28.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -88.0, -470.0, 0.0, 2.4, 0.0, 0, "GAIN ORIDE"},
            {Surface::kLeftConsole, Kind::kText, -88.0, -512.0, 0.0, 2.4, 0.0, 0, "NORM"},
            {Surface::kLeftConsole, Kind::kButton, -34.0, -488.0, 16.0, 0.0, 0.0, 0x8C9092, ""},
            {Surface::kLeftConsole, Kind::kText, -34.0, -474.0, 0.0, 2.6, 0.0, 0, "RESET"},
            {Surface::kLeftConsole, Kind::kPlate, -89.0, -576.0, 162.0, 94.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -89.0, -533.0, 0.0, 3.0, 0.0, 0, "VOL"},
            {Surface::kLeftConsole, Kind::kKnob, -148.0, -553.0, 13.0, 30.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -148.0, -541.0, 0.0, 2.6, 0.0, 0, "VOX"},
            {Surface::kLeftConsole, Kind::kKnob, -108.0, -553.0, 13.0, 30.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -108.0, -541.0, 0.0, 2.6, 0.0, 0, "ICS"},
            {Surface::kLeftConsole, Kind::kKnob, -70.0, -553.0, 13.0, 30.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -70.0, -541.0, 0.0, 2.6, 0.0, 0, "RWR"},
            {Surface::kLeftConsole, Kind::kKnob, -30.0, -553.0, 13.0, 30.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -30.0, -541.0, 0.0, 2.6, 0.0, 0, "WPN"},
            {Surface::kLeftConsole, Kind::kKnob, -148.0, -592.0, 13.0, 50.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -148.0, -580.0, 0.0, 2.6, 0.0, 0, "MIDS A"},
            {Surface::kLeftConsole, Kind::kKnob, -108.0, -592.0, 13.0, 50.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -108.0, -580.0, 0.0, 2.6, 0.0, 0, "MIDS B"},
            {Surface::kLeftConsole, Kind::kKnob, -70.0, -592.0, 13.0, 50.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -70.0, -580.0, 0.0, 2.6, 0.0, 0, "TCN"},
            {Surface::kLeftConsole, Kind::kKnob, -30.0, -592.0, 13.0, 50.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -30.0, -580.0, 0.0, 2.6, 0.0, 0, "AUX"},
            {Surface::kLeftConsole, Kind::kPlate, -89.0, -678.0, 162.0, 106.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -89.0, -629.0, 0.0, 3.0, 0.0, 0, "ILS"},
            {Surface::kLeftConsole, Kind::kKnob, -88.0, -654.0, 20.0, -30.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -88.0, -638.0, 0.0, 2.4, 0.0, 0, "CHANNEL"},
            {Surface::kLeftConsole, Kind::kToggle, -36.0, -654.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -36.0, -640.0, 0.0, 2.4, 0.0, 0, "UFC"},
            {Surface::kLeftConsole, Kind::kText, -36.0, -669.0, 0.0, 2.4, 0.0, 0, "MAN"},
            {Surface::kLeftConsole, Kind::kToggle, -144.0, -654.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -144.0, -640.0, 0.0, 2.4, 0.0, 0, "CIPHER"},
            {Surface::kLeftConsole, Kind::kText, -144.0, -669.0, 0.0, 2.4, 0.0, 0, "PLAIN"},
            {Surface::kLeftConsole, Kind::kText, -89.0, -682.0, 0.0, 3.0, 0.0, 0, "IFF"},
            {Surface::kLeftConsole, Kind::kText, -144.0, -690.0, 0.0, 2.4, 0.0, 0, "CRYPTO"},
            {Surface::kLeftConsole, Kind::kToggle, -144.0, -704.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -144.0, -719.0, 0.0, 2.4, 0.0, 0, "ZERO"},
            {Surface::kLeftConsole, Kind::kText, -88.0, -690.0, 0.0, 2.4, 0.0, 0, "MODE 4"},
            {Surface::kLeftConsole, Kind::kToggle, -88.0, -704.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -88.0, -719.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kText, -36.0, -690.0, 0.0, 2.4, 0.0, 0, "MASTER"},
            {Surface::kLeftConsole, Kind::kToggle, -36.0, -704.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -36.0, -719.0, 0.0, 2.4, 0.0, 0, "NORM"},
            // Left console, outside: starting, aerials, oxygen.
            {Surface::kLeftConsole, Kind::kPlate, -222.0, -262.0, 78.0, 90.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -222.0, -222.0, 0.0, 3.0, 0.0, 0, "APU"},
            {Surface::kLeftConsole, Kind::kToggle, -240.0, -244.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -240.0, -232.0, 0.0, 2.4, 0.0, 0, "ON"},
            {Surface::kLeftConsole, Kind::kText, -240.0, -260.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kLamp, -206.0, -244.0, 24.0, 10.0, 0.0, kGreenLamp, "READY"},
            {Surface::kLeftConsole, Kind::kText, -222.0, -270.0, 0.0, 2.6, 0.0, 0, "ENG CRANK"},
            {Surface::kLeftConsole, Kind::kToggle, -222.0, -288.0, 13.0, 0.0, 90.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -238.0, -288.0, 0.0, 2.6, 0.0, 0, "L"},
            {Surface::kLeftConsole, Kind::kText, -206.0, -288.0, 0.0, 2.6, 0.0, 0, "R"},
            {Surface::kLeftConsole, Kind::kPlate, -222.0, -366.0, 78.0, 110.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -222.0, -318.0, 0.0, 3.0, 0.0, 0, "ANT SEL"},
            {Surface::kLeftConsole, Kind::kText, -222.0, -328.0, 0.0, 2.4, 0.0, 0, "COMM 1"},
            {Surface::kLeftConsole, Kind::kToggle, -222.0, -340.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -204.0, -335.0, 0.0, 2.2, 0.0, 0, "UPPER"},
            {Surface::kLeftConsole, Kind::kText, -204.0, -345.0, 0.0, 2.2, 0.0, 0, "LOWER"},
            {Surface::kLeftConsole, Kind::kText, -240.0, -340.0, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kText, -222.0, -372.0, 0.0, 2.4, 0.0, 0, "IFF"},
            {Surface::kLeftConsole, Kind::kToggle, -222.0, -384.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -204.0, -379.0, 0.0, 2.2, 0.0, 0, "UPPER"},
            {Surface::kLeftConsole, Kind::kText, -204.0, -389.0, 0.0, 2.2, 0.0, 0, "LOWER"},
            {Surface::kLeftConsole, Kind::kText, -240.0, -384.0, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kLeftConsole, Kind::kPlate, -222.0, -476.0, 78.0, 102.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -222.0, -431.0, 0.0, 3.0, 0.0, 0, "OXYGEN"},
            {Surface::kLeftConsole, Kind::kKnob, -222.0, -458.0, 24.0, -40.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -240.0, -476.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kText, -204.0, -476.0, 0.0, 2.4, 0.0, 0, "ON"},
            {Surface::kLeftConsole, Kind::kText, -222.0, -488.0, 0.0, 2.4, 0.0, 0, "OBOGS"},
            {Surface::kLeftConsole, Kind::kToggle, -222.0, -503.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -222.0, -518.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kPlate, -222.0, -580.0, 78.0, 98.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -222.0, -540.0, 0.0, 2.6, 0.0, 0, "MC"},
            {Surface::kLeftConsole, Kind::kToggle, -222.0, -556.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -204.0, -550.0, 0.0, 2.2, 0.0, 0, "1 OFF"},
            {Surface::kLeftConsole, Kind::kText, -204.0, -562.0, 0.0, 2.2, 0.0, 0, "2 OFF"},
            {Surface::kLeftConsole, Kind::kText, -222.0, -578.0, 0.0, 2.6, 0.0, 0, "HYD ISOL"},
            {Surface::kLeftConsole, Kind::kToggle, -222.0, -596.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -204.0, -591.0, 0.0, 2.2, 0.0, 0, "ORIDE"},
            {Surface::kLeftConsole, Kind::kText, -222.0, -611.0, 0.0, 2.2, 0.0, 0, "NORM"},
            // Right console: electrics, air, lights inside, sensors, cipher.
            {Surface::kRightConsole, Kind::kPlate, 89.0, -42.0, 162.0, 76.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 120.0, -10.0, 0.0, 3.0, 0.0, 0, "ELEC"},
            {Surface::kRightConsole, Kind::kToggle, 60.0, -60.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 60.0, -47.0, 0.0, 2.6, 0.0, 0, "L GEN"},
            {Surface::kRightConsole, Kind::kText, 60.0, -75.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kToggle, 100.0, -44.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 100.0, -31.0, 0.0, 2.6, 0.0, 0, "BATT"},
            {Surface::kRightConsole, Kind::kText, 100.0, -59.0, 0.0, 2.4, 0.0, 0, "ORIDE"},
            {Surface::kRightConsole, Kind::kToggle, 146.0, -50.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 146.0, -37.0, 0.0, 2.6, 0.0, 0, "R GEN"},
            {Surface::kRightConsole, Kind::kText, 146.0, -65.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kPlate, 89.0, -132.0, 162.0, 100.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 24.0, -132.0, 0.0, 3.0, 0.0, 0, "ECS"},
            {Surface::kRightConsole, Kind::kText, 46.0, -92.0, 0.0, 2.4, 0.0, 0, "MODE"},
            {Surface::kRightConsole, Kind::kToggle, 46.0, -106.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 62.0, -101.0, 0.0, 2.2, 0.0, 0, "AUTO"},
            {Surface::kRightConsole, Kind::kText, 46.0, -121.0, 0.0, 2.2, 0.0, 0, "OFF/RAM"},
            {Surface::kRightConsole, Kind::kKnob, 98.0, -110.0, 28.0, -10.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 98.0, -90.0, 0.0, 2.6, 0.0, 0, "TEMP"},
            {Surface::kRightConsole, Kind::kText, 77.0, -122.0, 0.0, 2.4, 0.0, 0, "COLD"},
            {Surface::kRightConsole, Kind::kText, 121.0, -122.0, 0.0, 2.4, 0.0, 0, "HOT"},
            {Surface::kRightConsole, Kind::kText, 148.0, -90.0, 0.0, 2.4, 0.0, 0, "CABIN PRESS"},
            {Surface::kRightConsole, Kind::kToggle, 148.0, -104.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 148.0, -119.0, 0.0, 2.2, 0.0, 0, "RAM/DUMP"},
            {Surface::kRightConsole, Kind::kText, 46.0, -134.0, 0.0, 2.4, 0.0, 0, "PITOT"},
            {Surface::kRightConsole, Kind::kToggle, 46.0, -148.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 46.0, -163.0, 0.0, 2.4, 0.0, 0, "AUTO"},
            {Surface::kRightConsole, Kind::kText, 88.0, -134.0, 0.0, 2.4, 0.0, 0, "ENG ANTI ICE"},
            {Surface::kRightConsole, Kind::kToggle, 88.0, -148.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 88.0, -163.0, 0.0, 2.4, 0.0, 0, "TEST"},
            {Surface::kRightConsole, Kind::kText, 66.0, -172.0, 0.0, 2.6, 0.0, 0, "ANTI ICE"},
            {Surface::kRightConsole, Kind::kKnob, 138.0, -152.0, 25.0, 10.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 138.0, -134.0, 0.0, 2.4, 0.0, 0, "BLEED AIR"},
            {Surface::kRightConsole, Kind::kText, 120.0, -165.0, 0.0, 2.2, 0.0, 0, "L OFF"},
            {Surface::kRightConsole, Kind::kText, 156.0, -165.0, 0.0, 2.2, 0.0, 0, "R OFF"},
            {Surface::kRightConsole, Kind::kPlate, 89.0, -239.0, 162.0, 108.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 89.0, -190.0, 0.0, 3.0, 0.0, 0, "INTR LT"},
            {Surface::kRightConsole, Kind::kKnob, 40.0, -210.0, 19.0, 60.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 40.0, -196.0, 0.0, 2.4, 0.0, 0, "CONSOLES"},
            {Surface::kRightConsole, Kind::kText, 27.0, -223.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 53.0, -223.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kRightConsole, Kind::kKnob, 88.0, -210.0, 19.0, 60.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 88.0, -196.0, 0.0, 2.4, 0.0, 0, "INST PNL"},
            {Surface::kRightConsole, Kind::kText, 75.0, -223.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 101.0, -223.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kRightConsole, Kind::kKnob, 136.0, -210.0, 19.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 136.0, -196.0, 0.0, 2.4, 0.0, 0, "FLOOD"},
            {Surface::kRightConsole, Kind::kText, 123.0, -223.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 149.0, -223.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kRightConsole, Kind::kKnob, 86.0, -262.0, 19.0, 30.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 86.0, -248.0, 0.0, 2.4, 0.0, 0, "WARN/CAUT"},
            {Surface::kRightConsole, Kind::kText, 73.0, -275.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 99.0, -275.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kRightConsole, Kind::kKnob, 136.0, -262.0, 19.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 136.0, -248.0, 0.0, 2.4, 0.0, 0, "CHART"},
            {Surface::kRightConsole, Kind::kText, 123.0, -275.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 149.0, -275.0, 0.0, 2.2, 0.0, 0, "BRT"},
            {Surface::kRightConsole, Kind::kText, 40.0, -236.0, 0.0, 2.4, 0.0, 0, "LT TEST"},
            {Surface::kRightConsole, Kind::kToggle, 40.0, -250.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 40.0, -264.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 40.0, -270.0, 0.0, 2.2, 0.0, 0, "MODE NVG"},
            {Surface::kRightConsole, Kind::kToggle, 40.0, -280.0, 11.0, -1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kPlate, 89.0, -346.0, 162.0, 100.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 89.0, -301.0, 0.0, 3.0, 0.0, 0, "SNSR"},
            {Surface::kRightConsole, Kind::kText, 40.0, -308.0, 0.0, 2.4, 0.0, 0, "FLIR"},
            {Surface::kRightConsole, Kind::kToggle, 40.0, -322.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 40.0, -337.0, 0.0, 2.4, 0.0, 0, "STBY"},
            {Surface::kRightConsole, Kind::kText, 88.0, -308.0, 0.0, 2.4, 0.0, 0, "LTD/R"},
            {Surface::kRightConsole, Kind::kToggle, 88.0, -322.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 88.0, -337.0, 0.0, 2.4, 0.0, 0, "SAFE"},
            {Surface::kRightConsole, Kind::kText, 136.0, -308.0, 0.0, 2.4, 0.0, 0, "LST/NFLR"},
            {Surface::kRightConsole, Kind::kToggle, 136.0, -322.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 136.0, -337.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kKnob, 54.0, -368.0, 26.0, 45.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 54.0, -350.0, 0.0, 2.4, 0.0, 0, "RADAR"},
            {Surface::kRightConsole, Kind::kText, 33.0, -380.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 76.0, -380.0, 0.0, 2.2, 0.0, 0, "OPR"},
            {Surface::kRightConsole, Kind::kKnob, 128.0, -368.0, 26.0, 45.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 128.0, -350.0, 0.0, 2.4, 0.0, 0, "INS"},
            {Surface::kRightConsole, Kind::kText, 107.0, -380.0, 0.0, 2.2, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 150.0, -380.0, 0.0, 2.2, 0.0, 0, "NAV"},
            {Surface::kRightConsole, Kind::kText, 107.0, -358.0, 0.0, 2.2, 0.0, 0, "CV"},
            {Surface::kRightConsole, Kind::kText, 150.0, -358.0, 0.0, 2.2, 0.0, 0, "IFA"},
            {Surface::kRightConsole, Kind::kPlate, 89.0, -454.0, 162.0, 108.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 89.0, -405.0, 0.0, 3.0, 0.0, 0, "KY 58"},
            {Surface::kRightConsole, Kind::kKnob, 46.0, -430.0, 22.0, -30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 46.0, -414.0, 0.0, 2.4, 0.0, 0, "MODE"},
            {Surface::kRightConsole, Kind::kKnob, 132.0, -430.0, 22.0, -30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 132.0, -414.0, 0.0, 2.4, 0.0, 0, "FILL"},
            {Surface::kRightConsole, Kind::kKnob, 46.0, -480.0, 20.0, -30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 46.0, -464.0, 0.0, 2.4, 0.0, 0, "VOLUME"},
            {Surface::kRightConsole, Kind::kKnob, 132.0, -480.0, 20.0, -30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 132.0, -464.0, 0.0, 2.4, 0.0, 0, "POWER"},
            // Right console, outside: the windshield.
            {Surface::kRightConsole, Kind::kPlate, 222.0, -102.0, 78.0, 180.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 222.0, -20.0, 0.0, 3.0, 0.0, 0, "DEFOG"},
            {Surface::kRightConsole, Kind::kText, 222.0, -30.0, 0.0, 2.4, 0.0, 0, "HIGH"},
            {Surface::kRightConsole, Kind::kThumbwheel, 222.0, -72.0, 16.0, 60.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 222.0, -110.0, 0.0, 2.4, 0.0, 0, "LOW"},
            {Surface::kRightConsole, Kind::kText, 222.0, -126.0, 0.0, 2.4, 0.0, 0, "WINDSHIELD"},
            {Surface::kRightConsole, Kind::kText, 222.0, -131.5, 0.0, 2.4, 0.0, 0, "ANTI ICE"},
            {Surface::kRightConsole, Kind::kToggle, 222.0, -148.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 222.0, -164.0, 0.0, 2.4, 0.0, 0, "RAIN"},
            {Surface::kRightConsole, Kind::kText, 238.0, -148.0, 0.0, 2.4, 0.0, 0, "OFF"},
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
    add_f18_structure(solid, glass());
    for (const CockpitItem& item : all_items().items) {
        add_static_item(solid, f18_surface(item.surface), item);
    }
    return moved(solid.take(), kToF18);
}

core::MeshData canopy() {
    SolidBuilder solid;
    add_f18_canopy(solid);
    return moved(solid.take(), kToF18);
}

core::MeshData part(CockpitPart part) {
    return moved(f18_part(part), kToF18);
}

PartPose pose(CockpitPart part, const CockpitReadings& readings, double local_time_h) {
    return moved(f18_part_pose(part, readings, local_time_h), kToF18);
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
        HudGlass placed = glass();
        placed.center += kEyeBodyM - kPilotEyeBodyM;
        return CockpitDesign{
            .eye_body_m = kEyeBodyM,
            .hud = placed,
            .items = all_items().items,
            .body_from_surface = f18_body_from_surface,
            .body_from_gear_hinge = kToF18 * f18_gear_hinge(),
            .parts = kParts,
            .structure = structure,
            .canopy = canopy,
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

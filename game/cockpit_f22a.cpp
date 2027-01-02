#include "game/cockpit_design.h"
#include "game/cockpit_f22a_shapes.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_panels.h"
#include "game/cockpit_pieces.h"
#include "game/glass_displays.h"
#include "game/solid_builder.h"

#include <array>
#include <glm/ext/matrix_transform.hpp>
#include <vector>

namespace circuit::game {
namespace {

// Sizes of the displays are published. Which switch is where is read from pictures of a simulator of the
// aircraft: docs/reference/F22A.md. Everything is built around the eye of the F-16C's pilot, and kToF22 moves
// it.

constexpr glm::dvec3 kEyeBodyM{0.0, 1.03, -6.90};
const glm::dmat4 kToF22 = glm::translate(glm::dmat4(1.0), kEyeBodyM - kPilotEyeBodyM);

glm::dmat4 f22_body_from_surface(Surface surface) {
    return kToF22 * f22_surface(surface);
}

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
     {-180.0, -47.0},
     {4 * kInchMm, 3 * kInchMm},
     {600, 384},
     {200, 150},
     GlassPage::kCautions,
     false},
    {Surface::kMain,
     {180.0, -47.0},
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
        constexpr std::uint32_t kPaleKey = 0x9A9C9A;
        constexpr std::uint32_t kPaleKnob = 0x9C9EA2;
        constexpr std::uint32_t kGreenText = 0x50E070;
        const std::array others = std::to_array<CockpitItem>({
            // Integrated control panel.
            {Surface::kIcp, Kind::kPlate, 0.0, -51.0, 232.0, 102.0, 0.0, 1, ""},
            {Surface::kIcp, Kind::kLegendKey, -76.0, -15.0, 14.0, 12.0, 0.0, kPaleKey, "COM1"},
            {Surface::kIcp, Kind::kLegendKey, -55.0, -15.0, 14.0, 12.0, 0.0, kPaleKey, "COM2"},
            {Surface::kIcp, Kind::kLegendKey, -33.0, -15.0, 14.0, 12.0, 0.0, kPaleKey, "NAV"},
            {Surface::kIcp, Kind::kLegendKey, -11.0, -15.0, 14.0, 12.0, 0.0, kPaleKey, "STPT"},
            {Surface::kIcp, Kind::kLegendKey, 11.0, -15.0, 14.0, 12.0, 0.0, kPaleKey, "IFF"},
            {Surface::kIcp, Kind::kLegendKey, 32.0, -15.0, 14.0, 12.0, 0.0, kPaleKey, "ALT"},
            {Surface::kIcp, Kind::kLegendKey, 54.0, -15.0, 14.0, 12.0, 0.0, kPaleKey, "HUD"},
            {Surface::kIcp, Kind::kLegendKey, 75.0, -15.0, 14.0, 12.0, 0.0, kPaleKey, "OTHR"},
            {Surface::kIcp, Kind::kLegendKey, 97.0, -15.0, 14.0, 12.0, 0.0, kPaleKey, "DVR"},
            {Surface::kIcp, Kind::kCounter, -53.0, -31.0, 62.0, 9.5, 0.0, kGreenText, "UHF 305.00"},
            {Surface::kIcp, Kind::kButton, -10.0, -31.0, 9.0, 0.0, 0.0, kPaleKey, ""},
            {Surface::kIcp, Kind::kCounter, 30.0, -31.0, 56.0, 9.5, 0.0, kGreenText, "COM1"},
            {Surface::kIcp, Kind::kButton, -10.0, -46.0, 9.0, 0.0, 0.0, kPaleKey, ""},
            {Surface::kIcp, Kind::kCounter, 30.0, -46.0, 56.0, 9.5, 0.0, kGreenText, "VHF 124.00"},
            {Surface::kIcp, Kind::kButton, -10.0, -61.0, 9.0, 0.0, 0.0, kPaleKey, ""},
            {Surface::kIcp, Kind::kCounter, 30.0, -61.0, 56.0, 9.5, 0.0, kGreenText, "NAV"},
            {Surface::kIcp, Kind::kButton, -10.0, -76.0, 9.0, 0.0, 0.0, kPaleKey, ""},
            {Surface::kIcp, Kind::kCounter, 30.0, -76.0, 56.0, 9.5, 0.0, kGreenText, "----"},
            {Surface::kIcp, Kind::kButton, -10.0, -91.0, 9.0, 0.0, 0.0, kPaleKey, ""},
            {Surface::kIcp, Kind::kCounter, 30.0, -91.0, 56.0, 9.5, 0.0, kGreenText, "FREQ"},
            {Surface::kIcp, Kind::kLegendKey, -74.0, -47.0, 13.0, 11.0, 0.0, kPaleKey, "1"},
            {Surface::kIcp, Kind::kLegendKey, -53.0, -47.0, 13.0, 11.0, 0.0, kPaleKey, "2"},
            {Surface::kIcp, Kind::kLegendKey, -32.0, -47.0, 13.0, 11.0, 0.0, kPaleKey, "3"},
            {Surface::kIcp, Kind::kLegendKey, -74.0, -62.0, 13.0, 11.0, 0.0, kPaleKey, "4"},
            {Surface::kIcp, Kind::kLegendKey, -53.0, -62.0, 13.0, 11.0, 0.0, kPaleKey, "5"},
            {Surface::kIcp, Kind::kLegendKey, -32.0, -62.0, 13.0, 11.0, 0.0, kPaleKey, "6"},
            {Surface::kIcp, Kind::kLegendKey, -74.0, -77.0, 13.0, 11.0, 0.0, kPaleKey, "7"},
            {Surface::kIcp, Kind::kLegendKey, -53.0, -77.0, 13.0, 11.0, 0.0, kPaleKey, "8"},
            {Surface::kIcp, Kind::kLegendKey, -32.0, -77.0, 13.0, 11.0, 0.0, kPaleKey, "9"},
            {Surface::kIcp, Kind::kLegendKey, -74.0, -92.0, 13.0, 11.0, 0.0, kPaleKey, "CLR"},
            {Surface::kIcp, Kind::kLegendKey, -53.0, -92.0, 13.0, 11.0, 0.0, kPaleKey, "0"},
            {Surface::kIcp, Kind::kLegendKey, -32.0, -92.0, 13.0, 11.0, 0.0, kPaleKey, "UNDO"},
            {Surface::kIcp, Kind::kLegendKey, 74.0, -36.0, 11.0, 15.0, 0.0, kPaleKey, "A/P"},
            {Surface::kIcp, Kind::kLegendKey, 74.0, -55.0, 11.0, 15.0, 0.0, kPaleKey, "MRK"},
            {Surface::kIcp, Kind::kRocker, 74.0, -82.0, 10.0, 16.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kRocker, -102.0, -18.0, 10.0, 16.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kThumbwheel, -102.0, -48.0, 8.0, 20.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, -102.0, -34.5, 0.0, 2.4, 0.0, 0, "COM1"},
            {Surface::kIcp, Kind::kText, -102.0, -61.5, 0.0, 2.4, 0.0, 0, "VOL"},
            {Surface::kIcp, Kind::kThumbwheel, -102.0, -82.0, 8.0, 20.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, -102.0, -68.5, 0.0, 2.4, 0.0, 0, "COM2"},
            {Surface::kIcp, Kind::kText, -102.0, -95.5, 0.0, 2.4, 0.0, 0, "VOL"},
            {Surface::kIcp, Kind::kThumbwheel, 102.0, -48.0, 8.0, 20.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, 102.0, -34.5, 0.0, 2.4, 0.0, 0, "HUD"},
            {Surface::kIcp, Kind::kText, 102.0, -61.5, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kIcp, Kind::kThumbwheel, 102.0, -82.0, 8.0, 20.0, 0.0, 0, ""},
            {Surface::kIcp, Kind::kText, 102.0, -68.5, 0.0, 2.4, 0.0, 0, "ICP"},
            {Surface::kIcp, Kind::kText, 102.0, -95.5, 0.0, 2.4, 0.0, 0, "OFF"},
            // Keys under the two small displays.
            {Surface::kMain, Kind::kLegendKey, -216.0, -95.0, 11.0, 7.5, 0.0, 0, ""},
            {Surface::kMain, Kind::kLegendKey, -192.0, -95.0, 11.0, 7.5, 0.0, 0, ""},
            {Surface::kMain, Kind::kLegendKey, -168.0, -95.0, 11.0, 7.5, 0.0, 0, ""},
            {Surface::kMain, Kind::kLegendKey, -144.0, -95.0, 11.0, 7.5, 0.0, 0, ""},
            {Surface::kMain, Kind::kLegendKey, 144.0, -95.0, 11.0, 7.5, 0.0, 0, ""},
            {Surface::kMain, Kind::kLegendKey, 168.0, -95.0, 11.0, 7.5, 0.0, 0, ""},
            {Surface::kMain, Kind::kLegendKey, 192.0, -95.0, 11.0, 7.5, 0.0, 0, ""},
            {Surface::kMain, Kind::kLegendKey, 216.0, -95.0, 11.0, 7.5, 0.0, 0, ""},
            // Left of the knee: gear, and the plate with jettison, hook, brake and lights.
            {Surface::kLeftAux, Kind::kPlate, -54.0, 73.0, 94.0, 138.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kPlate, -157.0, 73.0, 104.0, 138.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kText, -27.0, 100.0, 0.0, 2.6, 0.0, 0, "UP"},
            {Surface::kLeftAux, Kind::kText, -29.0, 76.0, 0.0, 2.4, 0.0, 0, "LDG GR"},
            {Surface::kLeftAux, Kind::kText, -29.0, 58.0, 0.0, 2.2, 0.0, 0, "FULL"},
            {Surface::kLeftAux, Kind::kText, -29.0, 53.5, 0.0, 2.2, 0.0, 0, "RETRACT"},
            {Surface::kLeftAux, Kind::kText, -29.0, 49.0, 0.0, 2.2, 0.0, 0, "PULL"},
            {Surface::kLeftAux, Kind::kText, -28.0, 26.0, 0.0, 2.6, 0.0, 0, "DOWN"},
            {Surface::kLeftAux, Kind::kButton, -90.0, 100.0, 8.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kLeftAux, Kind::kText, -90.0, 91.0, 0.0, 2.4, 0.0, 0, "RESET"},
            {Surface::kLeftAux, Kind::kButton, -90.0, 40.0, 8.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kLeftAux, Kind::kText, -90.0, 31.0, 0.0, 2.4, 0.0, 0, "DN LOCK"},
            {Surface::kLeftAux, Kind::kText, -90.0, 27.0, 0.0, 2.4, 0.0, 0, "OVERRD"},
            {Surface::kLeftAux, Kind::kText, -157.0, 134.0, 0.0, 3.4, 0.0, 0, "MASTER"},
            {Surface::kLeftAux, Kind::kHazard, -184.0, 106.0, 34.0, 34.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kKnob, -184.0, 106.0, 27.0, -60.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftAux, Kind::kText, -160.0, 118.0, 0.0, 2.6, 0.0, 0, "AUX"},
            {Surface::kLeftAux, Kind::kText, -158.0, 98.0, 0.0, 2.6, 0.0, 0, "SEL"},
            {Surface::kLeftAux, Kind::kText, -184.0, 84.0, 0.0, 2.6, 0.0, 0, "MAN"},
            {Surface::kLeftAux, Kind::kText, -184.0, 127.0, 0.0, 2.6, 0.0, 0, "EMER JETT"},
            {Surface::kLeftAux, Kind::kToggle, -130.0, 106.0, 13.0, -1.0, 0.0, 0, "", true},
            {Surface::kLeftAux, Kind::kText, -116.0, 113.0, 0.0, 2.6, 0.0, 0, "ARM"},
            {Surface::kLeftAux, Kind::kText, -116.0, 99.0, 0.0, 2.6, 0.0, 0, "SAFE"},
            {Surface::kLeftAux, Kind::kText, -188.0, 70.0, 0.0, 2.6, 0.0, 0, "HOOK"},
            {Surface::kLeftAux, Kind::kToggle, -188.0, 54.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -176.0, 60.0, 0.0, 2.6, 0.0, 0, "UP"},
            {Surface::kLeftAux, Kind::kText, -176.0, 48.0, 0.0, 2.6, 0.0, 0, "DW"},
            {Surface::kLeftAux, Kind::kText, -157.0, 63.0, 0.0, 2.6, 0.0, 0, "PARK"},
            {Surface::kLeftAux, Kind::kText, -157.0, 58.5, 0.0, 2.6, 0.0, 0, "BRAKE"},
            {Surface::kLeftAux, Kind::kToggle, -157.0, 42.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -157.0, 26.0, 0.0, 2.6, 0.0, 0, "RELEASE"},
            {Surface::kLeftAux, Kind::kText, -124.0, 74.0, 0.0, 2.6, 0.0, 0, "LAND/"},
            {Surface::kLeftAux, Kind::kText, -124.0, 69.5, 0.0, 2.6, 0.0, 0, "TAXI LT"},
            {Surface::kLeftAux, Kind::kToggle, -126.0, 54.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -113.0, 61.0, 0.0, 2.6, 0.0, 0, "LDG"},
            {Surface::kLeftAux, Kind::kText, -113.0, 54.0, 0.0, 2.6, 0.0, 0, "OFF"},
            {Surface::kLeftAux, Kind::kText, -113.0, 47.0, 0.0, 2.6, 0.0, 0, "TAXI"},
            // Right of the knee: the battery.
            {Surface::kRightAux, Kind::kPlate, 116.0, 73.0, 40.0, 138.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kText, 116.0, 112.0, 0.0, 3.0, 0.0, 0, "BATT"},
            {Surface::kRightAux, Kind::kToggle, 116.0, 92.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 103.0, 98.0, 0.0, 2.6, 0.0, 0, "ON"},
            {Surface::kRightAux, Kind::kText, 102.0, 86.0, 0.0, 2.6, 0.0, 0, "OFF"},
            // Left console, inside: power, the engines, the flight controls.
            {Surface::kLeftConsole, Kind::kPlate, -69.0, -42.0, 112.0, 68.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -69.0, -14.0, 0.0, 3.0, 0.0, 0, "ELECTRIC"},
            {Surface::kLeftConsole, Kind::kToggle, -112.0, -38.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kToggle, -90.0, -38.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -101.0, -21.0, 0.0, 2.6, 0.0, 0, "GEN ON"},
            {Surface::kLeftConsole, Kind::kText, -101.0, -57.0, 0.0, 2.6, 0.0, 0, "OFF/RESET"},
            {Surface::kLeftConsole, Kind::kGuarded, -62.0, -40.0, 17.0, 28.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -62.0, -62.0, 0.0, 2.6, 0.0, 0, "RESET"},
            {Surface::kLeftConsole, Kind::kText, -30.0, -22.0, 0.0, 2.6, 0.0, 0, "APU"},
            {Surface::kLeftConsole, Kind::kToggle, -30.0, -38.0, 12.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -30.0, -54.0, 0.0, 2.6, 0.0, 0, "START"},
            {Surface::kLeftConsole, Kind::kText, -30.0, -58.5, 0.0, 2.6, 0.0, 0, "RUN/OFF"},
            {Surface::kLeftConsole, Kind::kPlate, -69.0, -406.0, 112.0, 62.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -69.0, -382.0, 0.0, 3.0, 0.0, 0, "ENGINES"},
            {Surface::kLeftConsole, Kind::kText, -98.0, -390.0, 0.0, 2.6, 0.0, 0, "FADEC"},
            {Surface::kLeftConsole, Kind::kToggle, -98.0, -406.0, 12.0, 0.0, 90.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -112.0, -406.0, 0.0, 2.6, 0.0, 0, "L"},
            {Surface::kLeftConsole, Kind::kText, -84.0, -406.0, 0.0, 2.6, 0.0, 0, "R"},
            {Surface::kLeftConsole, Kind::kText, -40.0, -390.0, 0.0, 2.6, 0.0, 0, "MOTOR"},
            {Surface::kLeftConsole, Kind::kButton, -40.0, -406.0, 15.0, 0.0, 0.0, 0xB01818, ""},
            {Surface::kLeftConsole, Kind::kPlate, -69.0, -512.0, 112.0, 138.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -69.0, -449.0, 0.0, 3.0, 0.0, 0, "FLCS"},
            {Surface::kLeftConsole, Kind::kGuarded, -102.0, -476.0, 17.0, 28.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -102.0, -498.0, 0.0, 2.6, 0.0, 0, "START/OFF"},
            {Surface::kLeftConsole, Kind::kGuarded, -102.0, -530.0, 17.0, 28.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -102.0, -552.0, 0.0, 2.6, 0.0, 0, "AT"},
            {Surface::kLeftConsole, Kind::kText, -62.0, -462.0, 0.0, 2.6, 0.0, 0, "NORM"},
            {Surface::kLeftConsole, Kind::kToggle, -62.0, -476.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -62.0, -491.0, 0.0, 2.6, 0.0, 0, "ALT FLAPS"},
            {Surface::kLeftConsole, Kind::kText, -30.0, -462.0, 0.0, 2.6, 0.0, 0, "YAW TRIM"},
            {Surface::kLeftConsole, Kind::kToggle, -30.0, -476.0, 12.0, 0.0, 90.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -44.0, -476.0, 0.0, 2.6, 0.0, 0, "L"},
            {Surface::kLeftConsole, Kind::kText, -17.0, -476.0, 0.0, 2.6, 0.0, 0, "R"},
            {Surface::kLeftConsole, Kind::kText, -46.0, -514.0, 0.0, 2.6, 0.0, 0, "ON"},
            {Surface::kLeftConsole, Kind::kToggle, -46.0, -530.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -46.0, -547.0, 0.0, 2.6, 0.0, 0, "AUTO"},
            // Left console, outside: fuel and lights.
            {Surface::kLeftConsole, Kind::kPlate, -204.0, -60.0, 140.0, 84.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -204.0, -25.0, 0.0, 3.0, 0.0, 0, "FUEL"},
            {Surface::kLeftConsole, Kind::kText, -256.0, -40.0, 0.0, 2.6, 0.0, 0, "DUMP ON"},
            {Surface::kLeftConsole, Kind::kToggle, -256.0, -56.0, 12.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -256.0, -71.0, 0.0, 2.6, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kKnob, -222.0, -56.0, 20.0, 30.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -222.0, -74.0, 0.0, 2.6, 0.0, 0, "EXT"},
            {Surface::kLeftConsole, Kind::kText, -186.0, -40.0, 0.0, 2.6, 0.0, 0, "AAR OPEN"},
            {Surface::kLeftConsole, Kind::kToggle, -186.0, -56.0, 12.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -186.0, -71.0, 0.0, 2.6, 0.0, 0, "CLOSE"},
            {Surface::kLeftConsole, Kind::kText, -153.0, -40.0, 0.0, 2.6, 0.0, 0, "AAR LT"},
            {Surface::kLeftConsole, Kind::kKnob, -153.0, -56.0, 16.0, -40.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -163.0, -71.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kText, -144.0, -71.0, 0.0, 2.4, 0.0, 0, "BRT"},
            {Surface::kLeftConsole, Kind::kPlate, -204.0, -145.0, 140.0, 80.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -204.0, -112.0, 0.0, 3.0, 0.0, 0, "EXT LTS"},
            {Surface::kLeftConsole, Kind::kKnob, -238.0, -145.0, 20.0, 10.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -238.0, -126.0, 0.0, 2.4, 0.0, 0, "POS/ANTICOL"},
            {Surface::kLeftConsole, Kind::kText, -260.0, -140.0, 0.0, 2.4, 0.0, 0, "ANTICOL"},
            {Surface::kLeftConsole, Kind::kText, -213.0, -142.0, 0.0, 2.4, 0.0, 0, "POS FLASH"},
            {Surface::kLeftConsole, Kind::kText, -254.0, -162.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kText, -222.0, -162.0, 0.0, 2.4, 0.0, 0, "POS"},
            {Surface::kLeftConsole, Kind::kKnob, -166.0, -145.0, 18.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -166.0, -128.0, 0.0, 2.4, 0.0, 0, "NORM"},
            {Surface::kLeftConsole, Kind::kText, -180.0, -160.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kText, -152.0, -160.0, 0.0, 2.4, 0.0, 0, "BRT"},
            {Surface::kLeftConsole, Kind::kText, -166.0, -170.0, 0.0, 2.4, 0.0, 0, "FORMATION"},
            {Surface::kLeftConsole, Kind::kPlate, -204.0, -240.0, 140.0, 106.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -204.0, -194.0, 0.0, 3.0, 0.0, 0, "INTERIOR LTS"},
            {Surface::kLeftConsole, Kind::kText, -256.0, -205.0, 0.0, 2.6, 0.0, 0, "MODE"},
            {Surface::kLeftConsole, Kind::kToggle, -256.0, -219.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -256.0, -234.0, 0.0, 2.4, 0.0, 0, "DAY/NVG"},
            {Surface::kLeftConsole, Kind::kKnob, -212.0, -219.0, 18.0, 40.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -212.0, -204.5, 0.0, 2.4, 0.0, 0, "CONSOLE"},
            {Surface::kLeftConsole, Kind::kText, -224.0, -233.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kText, -200.0, -233.0, 0.0, 2.4, 0.0, 0, "BRT"},
            {Surface::kLeftConsole, Kind::kKnob, -160.0, -219.0, 18.0, 40.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -160.0, -204.5, 0.0, 2.4, 0.0, 0, "PANEL"},
            {Surface::kLeftConsole, Kind::kText, -172.0, -233.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kText, -148.0, -233.0, 0.0, 2.4, 0.0, 0, "BRT"},
            {Surface::kLeftConsole, Kind::kKnob, -250.0, -266.0, 18.0, 40.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -250.0, -251.5, 0.0, 2.4, 0.0, 0, "CONSOLE FLOOD"},
            {Surface::kLeftConsole, Kind::kText, -262.0, -280.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kText, -238.0, -280.0, 0.0, 2.4, 0.0, 0, "BRT"},
            {Surface::kLeftConsole, Kind::kKnob, -202.0, -266.0, 18.0, 40.0, 0.0, kPaleKnob, ""},
            {Surface::kLeftConsole, Kind::kText, -202.0, -251.5, 0.0, 2.4, 0.0, 0, "PANEL FLOOD"},
            {Surface::kLeftConsole, Kind::kText, -214.0, -280.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kLeftConsole, Kind::kText, -190.0, -280.0, 0.0, 2.4, 0.0, 0, "BRT"},
            {Surface::kLeftConsole, Kind::kText, -158.0, -251.5, 0.0, 2.4, 0.0, 0, "LAMP TEST"},
            {Surface::kLeftConsole, Kind::kToggle, -158.0, -266.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -158.0, -281.0, 0.0, 2.4, 0.0, 0, "NVG"},
            // Right console, beside the stick: air, radios, oxygen.
            {Surface::kRightConsole, Kind::kPlate, 208.0, -62.0, 140.0, 92.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 208.0, -22.0, 0.0, 3.0, 0.0, 0, "ECS"},
            {Surface::kRightConsole, Kind::kHazard, 156.0, -44.0, 18.0, 30.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kToggle, 156.0, -44.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 156.0, -64.0, 0.0, 2.4, 0.0, 0, "DUMP"},
            {Surface::kRightConsole, Kind::kKnob, 200.0, -44.0, 18.0, 40.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 200.0, -30.0, 0.0, 2.4, 0.0, 0, "ECS"},
            {Surface::kRightConsole, Kind::kText, 188.0, -58.0, 0.0, 2.4, 0.0, 0, "COLD"},
            {Surface::kRightConsole, Kind::kText, 212.0, -58.0, 0.0, 2.4, 0.0, 0, "HOT"},
            {Surface::kRightConsole, Kind::kKnob, 248.0, -44.0, 18.0, 40.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 248.0, -30.0, 0.0, 2.4, 0.0, 0, "CABIN"},
            {Surface::kRightConsole, Kind::kText, 236.0, -58.0, 0.0, 2.4, 0.0, 0, "COLD"},
            {Surface::kRightConsole, Kind::kText, 260.0, -58.0, 0.0, 2.4, 0.0, 0, "HOT"},
            {Surface::kRightConsole, Kind::kText, 160.0, -73.0, 0.0, 2.4, 0.0, 0, "DEFOG"},
            {Surface::kRightConsole, Kind::kToggle, 160.0, -86.0, 12.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 176.0, -81.0, 0.0, 2.4, 0.0, 0, "MAN"},
            {Surface::kRightConsole, Kind::kText, 176.0, -91.0, 0.0, 2.4, 0.0, 0, "AUTO"},
            {Surface::kRightConsole, Kind::kKnob, 222.0, -84.0, 20.0, -20.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 222.0, -67.5, 0.0, 2.4, 0.0, 0, "AIR SOURCE"},
            {Surface::kRightConsole, Kind::kText, 204.0, -95.0, 0.0, 2.4, 0.0, 0, "DUMP"},
            {Surface::kRightConsole, Kind::kText, 240.0, -95.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kPlate, 208.0, -162.0, 140.0, 100.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 208.0, -117.5, 0.0, 3.0, 0.0, 0, "RADIO VOL"},
            {Surface::kRightConsole, Kind::kKnob, 162.0, -140.0, 17.0, -35.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 162.0, -126.0, 0.0, 2.4, 0.0, 0, "VOX"},
            {Surface::kRightConsole, Kind::kText, 150.0, -152.5, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 175.0, -152.5, 0.0, 2.4, 0.0, 0, "INC"},
            {Surface::kRightConsole, Kind::kKnob, 208.0, -140.0, 17.0, -35.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 208.0, -126.0, 0.0, 2.4, 0.0, 0, "ICS"},
            {Surface::kRightConsole, Kind::kText, 196.0, -152.5, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 221.0, -152.5, 0.0, 2.4, 0.0, 0, "INC"},
            {Surface::kRightConsole, Kind::kKnob, 254.0, -140.0, 17.0, -35.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 254.0, -126.0, 0.0, 2.4, 0.0, 0, "TCN"},
            {Surface::kRightConsole, Kind::kText, 242.0, -152.5, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 267.0, -152.5, 0.0, 2.4, 0.0, 0, "INC"},
            {Surface::kRightConsole, Kind::kKnob, 162.0, -184.0, 17.0, -10.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 162.0, -170.0, 0.0, 2.4, 0.0, 0, "MDS"},
            {Surface::kRightConsole, Kind::kText, 150.0, -196.5, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 175.0, -196.5, 0.0, 2.4, 0.0, 0, "INC"},
            {Surface::kRightConsole, Kind::kKnob, 208.0, -184.0, 17.0, -10.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 208.0, -170.0, 0.0, 2.4, 0.0, 0, "RCN"},
            {Surface::kRightConsole, Kind::kText, 196.0, -196.5, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 221.0, -196.5, 0.0, 2.4, 0.0, 0, "INC"},
            {Surface::kRightConsole, Kind::kKnob, 254.0, -184.0, 17.0, -10.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 254.0, -170.0, 0.0, 2.4, 0.0, 0, "AUX"},
            {Surface::kRightConsole, Kind::kText, 242.0, -196.5, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 267.0, -196.5, 0.0, 2.4, 0.0, 0, "INC"},
            {Surface::kRightConsole, Kind::kPlate, 208.0, -274.0, 140.0, 118.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 208.0, -220.5, 0.0, 3.0, 0.0, 0, "AUX COMM"},
            {Surface::kRightConsole, Kind::kText, 154.0, -238.0, 0.0, 2.4, 0.0, 0, "FREQ"},
            {Surface::kRightConsole, Kind::kCounter, 190.0, -238.0, 54.0, 13.0, 0.0, kGreenText, "124.000"},
            {Surface::kRightConsole, Kind::kKnob, 172.0, -256.0, 9.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kKnob, 190.0, -256.0, 9.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kKnob, 208.0, -256.0, 9.0, 0.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kKnob, 250.0, -244.0, 18.0, 60.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 250.0, -229.5, 0.0, 2.4, 0.0, 0, "BRT"},
            {Surface::kRightConsole, Kind::kText, 240.0, -259.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 166.0, -276.0, 0.0, 2.4, 0.0, 0, "ZEROIZE"},
            {Surface::kRightConsole, Kind::kGuarded, 166.0, -296.0, 17.0, 28.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kKnob, 236.0, -300.0, 22.0, -50.0, 0.0, kPaleKnob, ""},
            {Surface::kRightConsole, Kind::kText, 236.0, -281.0, 0.0, 2.4, 0.0, 0, "MODE"},
            {Surface::kRightConsole, Kind::kText, 213.0, -296.0, 0.0, 2.4, 0.0, 0, "MAN"},
            {Surface::kRightConsole, Kind::kText, 216.0, -312.0, 0.0, 2.4, 0.0, 0, "PRESET"},
            {Surface::kRightConsole, Kind::kText, 258.0, -312.0, 0.0, 2.4, 0.0, 0, "GUARD"},
            {Surface::kRightConsole, Kind::kPlate, 208.0, -410.0, 140.0, 142.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 208.0, -345.0, 0.0, 3.0, 0.0, 0, "OXYGEN"},
            {Surface::kRightConsole, Kind::kWindow, 172.0, -370.0, 26.0, 20.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 172.0, -356.0, 0.0, 2.4, 0.0, 0, "TEST"},
            {Surface::kRightConsole, Kind::kWindow, 244.0, -370.0, 26.0, 20.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 244.0, -356.0, 0.0, 2.4, 0.0, 0, "FLOW"},
            {Surface::kRightConsole, Kind::kText, 160.0, -412.0, 0.0, 2.4, 0.0, 0, "MIXTURE"},
            {Surface::kRightConsole, Kind::kToggle, 160.0, -430.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 176.0, -424.0, 0.0, 2.4, 0.0, 0, "FULL"},
            {Surface::kRightConsole, Kind::kText, 176.0, -436.0, 0.0, 2.4, 0.0, 0, "AUTO"},
            {Surface::kRightConsole, Kind::kToggle, 206.0, -430.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 225.0, -424.0, 0.0, 2.4, 0.0, 0, "NORMAL"},
            {Surface::kRightConsole, Kind::kText, 225.0, -436.0, 0.0, 2.4, 0.0, 0, "BYPASS"},
            {Surface::kRightConsole, Kind::kText, 254.0, -412.0, 0.0, 2.4, 0.0, 0, "OBOGS"},
            {Surface::kRightConsole, Kind::kToggle, 254.0, -430.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 254.0, -446.0, 0.0, 2.4, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kPlate, 72.0, -414.0, 112.0, 60.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 50.0, -396.0, 0.0, 2.6, 0.0, 0, "CNI"},
            {Surface::kRightConsole, Kind::kToggle, 50.0, -412.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 50.0, -428.0, 0.0, 2.6, 0.0, 0, "OFF"},
            {Surface::kRightConsole, Kind::kText, 90.0, -396.0, 0.0, 2.6, 0.0, 0, "AUX/ACP"},
            {Surface::kRightConsole, Kind::kToggle, 90.0, -412.0, 12.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 90.0, -428.0, 0.0, 2.6, 0.0, 0, "OFF"},
        });
        for (const CockpitItem& item : others) {
            made.items.push_back(item);
        }
        return made;
    }();
    return all;
}

/// 4.5 inches high and wider than that of the F-16C, as high above the panel.
HudGlass glass() {
    HudGlass glass = hud_glass();
    glass.center = {0.0, 1.200, -3.42};
    glass.half_width_m = 0.105;
    glass.half_height_m = 0.080;
    return glass;
}

core::MeshData structure() {
    SolidBuilder solid;
    add_f22_structure(solid, glass());
    for (const CockpitItem& item : all_items().items) {
        add_static_item(solid, f22_surface(item.surface), item);
    }
    return moved(solid.take(), kToF22);
}

core::MeshData part(CockpitPart part) {
    return moved(f22_part(part), kToF22);
}

PartPose pose(CockpitPart part, const CockpitReadings& readings, double local_time_h) {
    return moved(f22_part_pose(part, readings, local_time_h), kToF22);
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
        HudGlass placed = glass();
        placed.center += kEyeBodyM - kPilotEyeBodyM;
        return CockpitDesign{
            .eye_body_m = kEyeBodyM,
            .hud = placed,
            .items = all_items().items,
            .body_from_surface = f22_body_from_surface,
            .body_from_gear_hinge = kToF22 * f22_gear_hinge(),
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
            .labels = {.engine = "START/OFF", .parking_brake = "PARK", .panel_lights = "CONSOLE"},
        };
    }();
    return design;
}

} // namespace circuit::game

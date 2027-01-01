#include "game/cockpit_design.h"
#include "game/cockpit_displays.h"
#include "game/cockpit_mesh.h"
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

// The size of the display is published, the arrangement is read from photographs and descriptions, and the
// rest is estimated: docs/reference/F35A.md. Like that of the F-22A it is built around the eye of the F-16C's
// pilot, and kToF35 moves it.

constexpr glm::dvec3 kEyeBodyM{0.0, 0.98, -6.05};
const glm::dmat4 kToF35 = glm::translate(glm::dmat4(1.0), kEyeBodyM - kPilotEyeBodyM);

glm::dmat4 f35_body_from_surface(Surface surface) {
    return kToF35 * body_from_surface(surface);
}

/// The edge of the opening in f35a_lod0.glb; the walls are inside its skin.
constexpr std::array<TubStation, 13> kStations = {{
    {-4.25, 0.048, 0.697, 0.300},
    {-4.10, 0.192, 0.723, 0.350},
    {-4.00, 0.260, 0.728, 0.400},
    {-3.75, 0.360, 0.749, 0.480},
    {-3.50, 0.438, 0.756, 0.530},
    {-3.25, 0.484, 0.797, 0.560},
    {-2.85, 0.524, 0.858, 0.560},
    {-2.55, 0.529, 0.924, 0.560},
    {-2.20, 0.497, 1.020, 0.560},
    {-2.00, 0.475, 1.062, 0.540},
    {-1.75, 0.390, 1.157, 0.450},
    {-1.52, 0.266, 1.293, 0.300},
    {-1.36, 0.030, 1.385, 0.100},
}};

/// From the instrument panel to the front edge of the canopy, a little above the edge of the opening.
constexpr std::array<DeckStation, 5> kDeck{{{-3.43, 0.450, 0.785, 0.84},
                                            {-3.70, 0.376, 0.768, 0.83},
                                            {-3.98, 0.268, 0.745, 0.81},
                                            {-4.17, 0.120, 0.735, 0.765},
                                            {-4.27, 0.020, 0.708, 0.712}}};

// One touch display, 20 by 8 inches. The pilot divides it: here into four pages next to each other, each with
// a small one below it and its keys above it.
constexpr double kPortalMm = 127.0;
constexpr double kPageMm = 125.0;
constexpr double kMiddleOfPagesMm = -104.0;
constexpr double kMiddleOfSmallPagesMm = -194.0;
constexpr double kKeysMm = -31.5;
constexpr double portal_mm(std::size_t i) {
    return (static_cast<double>(i) - 1.5) * kPortalMm;
}
constexpr glm::uvec2 kSheetPx{1000, 350};
constexpr std::array<GlassDisplay, 9> kDisplays = [] {
    constexpr std::array kPages{GlassPage::kAttitude, GlassPage::kSituation, GlassPage::kStores,
                                GlassPage::kEngines};
    constexpr std::array kSmallPages{GlassPage::kStandby, GlassPage::kRadios, GlassPage::kCautions,
                                     GlassPage::kEngineFuel};
    std::array<GlassDisplay, 9> displays{};
    for (std::size_t i = 0; i < 4; ++i) {
        const auto column = static_cast<unsigned>(250 * i);
        displays.at(i) = {Surface::kMain,
                          {portal_mm(i), kMiddleOfPagesMm},
                          {kPageMm, kPageMm},
                          {column, 0},
                          {250, 250},
                          kPages.at(i),
                          false};
        displays.at(4 + i) = {Surface::kMain,
                              {portal_mm(i), kMiddleOfSmallPagesMm},
                              {kPageMm, 50.0},
                              {column, 250},
                              {250, 100},
                              kSmallPages.at(i),
                              false};
    }
    // Standby flight display between the knees. It shares its picture with the one on the left.
    displays.at(8) = {Surface::kPedestal, {0.0, -262.0},       {105.0, 42.0}, {0, 250},
                      {250, 100},         GlassPage::kStandby, false};
    return displays;
}();

struct Items {
    std::vector<CockpitItem> items;
    std::vector<PageKey> page_keys;
};

const Items& all_items() {
    static const Items all = [] {
        Items made;
        made.items.push_back(
            {Surface::kMain, Kind::kPlate, 0.0, -121.0, 4.0 * kPortalMm + 14.0, 214.0, 0.0, 0, ""});
        made.items.push_back(
            {Surface::kMain, Kind::kWindow, 0.0, -121.0, 4.0 * kPortalMm, 8.0 * 25.4, 0.0, 0, ""});
        for (std::size_t i = 0; i < 4; ++i) {
            for (std::size_t key = 0; key < kPageKeys.size(); ++key) {
                made.page_keys.push_back({made.items.size(), i, static_cast<int>(key)});
                made.items.push_back({Surface::kMain, Kind::kTouchKey,
                                      portal_mm(i) + (static_cast<double>(key) - 2.0) * 25.0, kKeysMm, 23.0,
                                      14.0, 0.0, 0, kPageKeys.at(key)});
            }
        }
        add_bezel(kDisplays.back(), kDisplays.size() - 1, made.items, made.page_keys);
        constexpr std::uint32_t kRedLamp = 0xE83020;
        constexpr std::uint32_t kAmberLamp = 0xF0B020;
        const std::array others = std::to_array<CockpitItem>({
            // At both ends of the display, and below it.
            {Surface::kMain, Kind::kLamp, -290.0, -50.0, 36.0, 16.0, 0.0, kAmberLamp, "MASTER|CAUTION"},
            {Surface::kMain, Kind::kLamp, -290.0, -76.0, 36.0, 14.0, 0.0, kRedLamp, "FIRE"},
            {Surface::kMain, Kind::kLamp, 290.0, -50.0, 36.0, 16.0, 0.0, kRedLamp, "WARNING"},
            {Surface::kMain, Kind::kLamp, 290.0, -76.0, 36.0, 14.0, 0.0, kAmberLamp, "IPP"},
            {Surface::kMain, Kind::kPlate, -190.0, -266.0, 150.0, 56.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kToggle, -235.0, -262.0, 13.0, -1.0, 0.0, 0, "", true},
            {Surface::kMain, Kind::kText, -235.0, -246.0, 0.0, 3.0, 0.0, 0, "ARM"},
            {Surface::kMain, Kind::kText, -235.0, -278.0, 0.0, 3.0, 0.0, 0, "SAFE"},
            {Surface::kMain, Kind::kText, -178.0, -246.0, 0.0, 3.0, 0.0, 0, "MASTER ARM"},
            {Surface::kMain, Kind::kButton, -150.0, -262.0, 17.0, 0.0, 0.0, 0xC82020, ""},
            {Surface::kMain, Kind::kText, -150.0, -278.0, 0.0, 2.9, 0.0, 0, "EMER JETT"},
            {Surface::kMain, Kind::kPlate, 190.0, -266.0, 150.0, 56.0, 0.0, 1, ""},
            {Surface::kMain, Kind::kToggle, 145.0, -262.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, 145.0, -278.0, 0.0, 3.0, 0.0, 0, "ENGINE"},
            {Surface::kMain, Kind::kToggle, 190.0, -262.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kMain, Kind::kText, 190.0, -278.0, 0.0, 3.0, 0.0, 0, "ICE"},
            {Surface::kMain, Kind::kButton, 235.0, -262.0, 15.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kMain, Kind::kText, 235.0, -278.0, 0.0, 2.9, 0.0, 0, "DIM"},
            // Left of the pilot's knee: landing gear and brakes.
            {Surface::kLeftAux, Kind::kPlate, -62.0, 262.0, 112.0, 118.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kText, -62.0, 312.0, 0.0, 3.4, 0.0, 0, "LANDING GEAR"},
            {Surface::kLeftAux, Kind::kButton, -100.0, 222.0, 15.0, 0.0, 0.0, 0x30343A, ""},
            {Surface::kLeftAux, Kind::kText, -94.0, 208.0, 0.0, 2.9, 0.0, 0, "HORN"},
            {Surface::kLeftAux, Kind::kPlate, -62.0, 130.0, 112.0, 116.0, 0.0, 1, ""},
            {Surface::kLeftAux, Kind::kText, -62.0, 179.0, 0.0, 3.4, 0.0, 0, "LIGHTS"},
            {Surface::kLeftAux, Kind::kToggle, -95.0, 146.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -95.0, 162.0, 0.0, 3.0, 0.0, 0, "LAND"},
            {Surface::kLeftAux, Kind::kText, -95.0, 130.0, 0.0, 3.0, 0.0, 0, "TAXI"},
            {Surface::kLeftAux, Kind::kToggle, -62.0, 146.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -62.0, 162.0, 0.0, 3.0, 0.0, 0, "ANTISKID"},
            {Surface::kLeftAux, Kind::kText, -62.0, 130.0, 0.0, 3.0, 0.0, 0, "PARK"},
            {Surface::kLeftAux, Kind::kToggle, -29.0, 146.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kText, -29.0, 162.0, 0.0, 3.0, 0.0, 0, "HOOK"},
            {Surface::kLeftAux, Kind::kText, -29.0, 130.0, 0.0, 3.0, 0.0, 0, "UP"},
            {Surface::kLeftAux, Kind::kHazard, -62.0, 96.0, 84.0, 8.0, 0.0, 0, ""},
            {Surface::kLeftAux, Kind::kLever, -62.0, 84.0, 40.0, 9.0, 0.0, 0xE0A010, ""},
            // Right of the knee: power.
            {Surface::kRightAux, Kind::kPlate, 62.0, 262.0, 112.0, 118.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kText, 62.0, 312.0, 0.0, 3.4, 0.0, 0, "POWER"},
            {Surface::kRightAux, Kind::kToggle, 29.0, 268.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 29.0, 252.0, 0.0, 3.0, 0.0, 0, "BATTERY"},
            {Surface::kRightAux, Kind::kToggle, 62.0, 268.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 62.0, 252.0, 0.0, 3.0, 0.0, 0, "IPP"},
            {Surface::kRightAux, Kind::kToggle, 95.0, 268.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 95.0, 252.0, 0.0, 3.0, 0.0, 0, "GEN"},
            {Surface::kRightAux, Kind::kKnob, 34.0, 226.0, 20.0, -30.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 34.0, 209.0, 0.0, 3.0, 0.0, 0, "TEMP"},
            {Surface::kRightAux, Kind::kKnob, 90.0, 226.0, 20.0, 40.0, 0.0, 0, ""},
            {Surface::kRightAux, Kind::kText, 90.0, 209.0, 0.0, 3.0, 0.0, 0, "FLOW"},
            {Surface::kRightAux, Kind::kPlate, 62.0, 130.0, 112.0, 116.0, 0.0, 1, ""},
            {Surface::kRightAux, Kind::kCard, 62.0, 130.0, 84.0, 60.0, 0.0, 0, ""},
            // Consoles: nearly everything else is on the display.
            {Surface::kLeftConsole, Kind::kPlate, -70.0, -65.0, 118.0, 110.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -70.0, -19.0, 0.0, 3.4, 0.0, 0, "FLIGHT CONTROLS"},
            {Surface::kLeftConsole, Kind::kKnob, -40.0, -50.0, 20.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -40.0, -67.0, 0.0, 3.0, 0.0, 0, "TRIM"},
            {Surface::kLeftConsole, Kind::kToggle, -95.0, -50.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -95.0, -66.0, 0.0, 3.0, 0.0, 0, "RESET"},
            {Surface::kLeftConsole, Kind::kToggle, -68.0, -92.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -68.0, -108.0, 0.0, 3.0, 0.0, 0, "STEERING"},
            {Surface::kLeftConsole, Kind::kPlate, -140.0, -450.0, 250.0, 130.0, 0.0, 1, ""},
            {Surface::kLeftConsole, Kind::kText, -140.0, -394.0, 0.0, 3.4, 0.0, 0, "ENGINE"},
            {Surface::kLeftConsole, Kind::kKnob, -60.0, -440.0, 20.0, 90.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -60.0, -457.0, 0.0, 3.0, 0.0, 0, "START"},
            {Surface::kLeftConsole, Kind::kToggle, -120.0, -440.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -120.0, -456.0, 0.0, 3.0, 0.0, 0, "FUEL"},
            {Surface::kLeftConsole, Kind::kToggle, -180.0, -440.0, 13.0, -1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -180.0, -456.0, 0.0, 3.0, 0.0, 0, "REFUEL"},
            {Surface::kLeftConsole, Kind::kToggle, -230.0, -440.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kLeftConsole, Kind::kText, -230.0, -456.0, 0.0, 3.0, 0.0, 0, "OXYGEN"},
            {Surface::kRightConsole, Kind::kPlate, 170.0, -120.0, 180.0, 190.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 170.0, -34.0, 0.0, 3.4, 0.0, 0, "LIGHTS"},
            {Surface::kRightConsole, Kind::kKnob, 115.0, -70.0, 20.0, 60.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 115.0, -87.0, 0.0, 3.0, 0.0, 0, "DISPLAY"},
            {Surface::kRightConsole, Kind::kKnob, 170.0, -70.0, 20.0, 60.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 170.0, -87.0, 0.0, 3.0, 0.0, 0, "FLOOD"},
            {Surface::kRightConsole, Kind::kKnob, 225.0, -70.0, 20.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 225.0, -87.0, 0.0, 3.0, 0.0, 0, "FORMATION"},
            {Surface::kRightConsole, Kind::kToggle, 115.0, -130.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 115.0, -146.0, 0.0, 3.0, 0.0, 0, "POSITION"},
            {Surface::kRightConsole, Kind::kToggle, 170.0, -130.0, 13.0, 1.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 170.0, -146.0, 0.0, 3.0, 0.0, 0, "STROBE"},
            {Surface::kRightConsole, Kind::kToggle, 225.0, -130.0, 13.0, 0.0, 0.0, 0, ""},
            {Surface::kRightConsole, Kind::kText, 225.0, -146.0, 0.0, 3.0, 0.0, 0, "CANOPY"},
            {Surface::kRightConsole, Kind::kPlate, 140.0, -640.0, 250.0, 160.0, 0.0, 1, ""},
            {Surface::kRightConsole, Kind::kText, 140.0, -569.0, 0.0, 3.4, 0.0, 0, "MISSION DATA"},
            {Surface::kRightConsole, Kind::kLegendKey, 140.0, -610.0, 60.0, 26.0, 0.0, 0, "EJECT"},
        });
        for (const CockpitItem& item : others) {
            made.items.push_back(item);
        }
        return made;
    }();
    return all;
}

glm::dvec2 mm(double x, double y) {
    return glm::dvec2(x, y) * 0.001;
}

void add_panel(SolidBuilder& solid) {
    solid.set_frame(body_from_surface(Surface::kMain));
    solid.plate({mm(-318, -352), mm(318, -352), mm(318, -40), mm(258, -4), mm(-258, -4), mm(-318, -40)},
                -0.012, 0.0, kPanelGray);
    add_glareshield(solid,
                    {mm(-330, -300), mm(-328, -36), mm(-262, 4), mm(262, 4), mm(328, -36), mm(330, -300)});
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
    // The standby display between the knees stands on a foot.
    solid.set_frame(body_from_surface(Surface::kPedestal));
    solid.box({-0.066, -0.300, -0.05}, {0.066, -0.225, -0.0005}, kPanelGray);
    solid.set_frame(glm::dmat4(1.0));
    solid.skin({ring({0.0, 0.76, -3.36}, {0.055, 0.0, 0.0}, {0.0, 0.0, 0.035}, 8.0),
                ring({0.0, kCockpitFloorM, -3.40}, {0.065, 0.0, 0.0}, {0.0, 0.0, 0.05}, 8.0)},
               kPanelGray);
}

core::MeshData structure() {
    SolidBuilder solid;
    add_tub(solid, kStations);
    add_console_bodies(solid);
    add_panel(solid);
    add_deck(solid, kDeck);
    add_seat(solid);
    add_side_stick_box(solid);
    add_pedal_rails(solid);
    add_throttle_rail(solid, 1);
    for (const CockpitItem& item : all_items().items) {
        add_static_item(solid, body_from_surface(item.surface), item);
    }
    add_gear_guide(solid);
    return moved(solid.take(), kToF35);
}

core::MeshData part(CockpitPart part) {
    if (part != CockpitPart::kThrottle) {
        return moved(glass_part(part), kToF35);
    }
    // One engine and one throttle, as in the F-16C, but its foot stands in the slot of the rail.
    return moved(cockpit_part(part), glm::translate(kToF35, glm::dvec3(0.045, 0.0, 0.0)));
}

PartPose pose(CockpitPart part, const CockpitReadings& readings, double local_time_h) {
    return moved(glass_part_pose(part, readings, local_time_h), kToF35);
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

const CockpitDesign& f35a_cockpit() {
    static const CockpitDesign design = [] {
        return CockpitDesign{
            .eye_body_m = kEyeBodyM,
            .hud = helmet_glass(kEyeBodyM),
            .has_helmet_display = true,
            .items = all_items().items,
            .body_from_surface = f35_body_from_surface,
            .body_from_gear_hinge = kToF35 * glass_gear_hinge(),
            .parts = kParts,
            .structure = structure,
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

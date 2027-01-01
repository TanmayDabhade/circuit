#pragma once

#include <cstdint>
#include <glm/mat4x4.hpp>
#include <span>
#include <string_view>

namespace circuit::game {

/// A cockpit is a list of what is on its panels. Here is that of the F-16C Block 50/52; cockpit_design.h has
/// the others. Where its numbers come from, and which of them are estimates, is in
/// docs/reference/F16C_COCKPIT.md.

/// The flat surfaces that carry the panels.
enum class Surface : std::uint8_t {
    kMain,         ///< Instrument panel. Origin at its upper edge, on the centreline.
    kEyebrow,      ///< Warning lights, raised above the instrument panel; same origin.
    kIcp,          ///< Integrated control panel, which stands out below the head-up display.
    kPedestal,     ///< Flight instruments between the pilot's knees.
    kLeftAux,      ///< Landing gear panel. Origin at its lower inner corner.
    kRightAux,     ///< Fuel, caution lights. Origin at its lower inner corner.
    kLeftConsole,  ///< Origin at its front inner corner.
    kRightConsole, ///< Origin at its front inner corner.
};
inline constexpr int kSurfaceCount = 8;

enum class Kind : std::uint8_t {
    kPlate,        ///< Black panel. Colour 1: with fasteners at its corners; any other is its paint.
    kText,         ///< `height_mm` is the height of capitals.
    kColumnText,   ///< Letters below each other.
    kToggle,       ///< `width_mm` is the nut's diameter, `height_mm` the position: 1 up, 0 centre, -1 down.
    kKnob,         ///< `width_mm` is the diameter, `height_mm` where it points, in degrees clockwise from up.
                   ///< With a colour it is a bar to grip, of that colour.
    kButton,       ///< Round, `width_mm` is the diameter.
    kLegendButton, ///< Round with a legend.
    kLegendKey,    ///< Rectangular with a legend. With a colour that is its face.
    kLamp,         ///< Rectangular light with a legend that shows when it is lit.
    kRoundLamp,
    kWindow,     ///< Dark glass over a display.
    kCounter,    ///< Dark window with a frame, and its text in its colour.
    kThumbwheel, ///< Turns about the short side.
    kHazard,     ///< Black and yellow stripes.
    kWireGuard,
    kSwitchGuard, ///< Red cover beside a switch.
    kCard,        ///< Pale card to write on.
    kLever,       ///< Flat coloured lever.
    kTouchKey,    ///< A field of a touch display with its word.
    kGuarded,     ///< A switch under a cover, red or in its colour, which a click lifts.
    kRocker,      ///< Pressed at its upper or lower end: brighter and darker.
    kPaddle,      ///< A flat handle with its word on it, in a slot. A click moves it down, and up again.
};

/// One thing on a panel. Lengths are millimetres in the surface: x to the right and y up as the pilot sees
/// it, which on the consoles is forward.
struct CockpitItem {
    Surface surface;
    Kind kind;
    double x_mm;
    double y_mm;
    double width_mm;
    double height_mm;
    double turn_deg; ///< Counter-clockwise.
    std::uint32_t color;
    std::string_view text; ///< A bar breaks the line.
    bool master_arm = false;
};

std::span<const CockpitItem> cockpit_items();

/// Whether a click moves it.
bool is_movable(Kind kind);

/// From metres in a surface, with z towards the pilot, to body axes.
glm::dmat4 body_from_surface(Surface surface);

/// The eye of the pilot of an F-16C with the head at rest, in body axes.
inline constexpr glm::dvec3 kPilotEyeBodyM{0.0, 1.25, -2.75};

/// The glass of the head-up display: its centre, and half its width and height along its own axes.
struct HudGlass {
    glm::dvec3 center;
    glm::dvec3 right;
    glm::dvec3 up;
    double half_width_m;
    double half_height_m;
    /// How much larger it would look at the distance of that of the F-16C. Its picture is as fine as that.
    double nearness = 1.0;
};
HudGlass hud_glass();

} // namespace circuit::game

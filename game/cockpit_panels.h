#pragma once

#include "game/cockpit_layout.h"
#include "game/cockpit_mesh.h"
#include "game/solid_builder.h"

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <span>

namespace circuit::game {

/// Half the distance between the middles of the rudder pedals.
inline constexpr double kPedalApartM = 0.23;
// What cockpit_part_pose() turns the stick and the pedals about, and where the end of the gear handle is from
// its hinge. A cockpit with shapes of its own builds them around these. Estimated.
inline constexpr glm::dvec3 kStickPivotM{0.2965, 0.545, -3.205};
inline constexpr double kPedalPivotHeightM = 0.33;
inline constexpr double kPedalForwardM = -3.83;
inline constexpr double kGearHandleReachM = 0.085;

/// One thing on a panel that does not move. Movable ones are in cockpit_switches().
void add_static_item(SolidBuilder& solid, const glm::dmat4& surface, const CockpitItem& item);

/// Everything on the panels of the F-16C that stays where it is, with the faces of the instruments.
void add_panels(SolidBuilder& solid);

/// A point of the drawing the panels were read from, in metres on a surface.
glm::dvec2 from_drawing(Surface surface, double x_px, double y_px);
/// Length on the drawing, in metres.
constexpr double from_drawing(double px) {
    return px / 2750.0;
}

/// A round instrument with a scale and a needle.
struct Mark {
    double value;
    double angle_deg; ///< Clockwise from the top.
};
struct Dial {
    Surface surface;
    glm::dvec2 center_px;
    double radius_px;
    std::span<const CockpitPart> needles;
    std::span<const Mark> marks;
    int ticks_between; ///< Small ones from one mark to the next.
    std::string_view title;
    double label_divisor; ///< Labels show the value divided by this.
};
std::span<const Dial> dials();

/// Centre of the ball of the attitude indicator (or the standby one), and its radius. It stands out of the
/// panel so far that a cap of it shows.
struct Ball {
    glm::dmat4 body_from_center;
    double radius_m;
};
Ball attitude_ball(bool standby);
/// Height of a needle or card above its panel.
inline constexpr double kNeedleHeightM = 0.0045;

/// Hinge of the gear handle, behind the middle of its slot. Its x axis is the hinge.
glm::dmat4 f16c_gear_hinge();

} // namespace circuit::game

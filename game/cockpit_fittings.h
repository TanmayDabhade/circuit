#pragma once

#include "game/cockpit_paint.h"
#include "game/cockpit_pieces.h"
#include "game/solid_builder.h"

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <initializer_list>
#include <span>
#include <string_view>

namespace circuit::game {

// Small things that cockpits with shapes of their own are put together from.

/// Dark heads of bolts.
inline constexpr Paint kFastener{0.060, 0.058, 0.056, 0.0, Finish::kMetal};

/// A point on a panel, from millimetres.
glm::dvec2 mm(double x, double y);

/// A panel at `origin`: upright at a lean of 0, flat with its top forward at 90. Turned about the vertical.
glm::dmat4 turned_to(const glm::dvec3& origin, double lean_deg, double turn_deg = 0.0);

/// z along `out`, x along `right` as far as that allows.
glm::dmat4 lying(const glm::dvec3& place, const glm::dvec3& out, const glm::dvec3& right);

/// The edge of the opening at `z_m`, between two of the stations.
TubStation station_at(std::span<const TubStation> stations, double z_m);

/// A flat screw with a cross.
void add_screw_head(SolidBuilder& solid, const glm::dvec2& at, double z, double radius, const Paint& paint);

/// A cover plate with screws along its edge.
void add_cover(SolidBuilder& solid, const glm::dvec2& middle, const glm::dvec2& half, double z,
               const Paint& paint, int across, int along);

/// A round instrument whose needle stays where it is: nothing behind it is simulated. The `numbers` are
/// spread evenly from `from_deg` to `to_deg`, clockwise from the top. A bar in the caption breaks the line.
void add_dial(SolidBuilder& solid, const glm::dvec2& middle, double radius, std::string_view caption,
              std::initializer_list<std::string_view> numbers, double from_deg, double to_deg,
              double needle_deg);

/// Where a round display is on a panel, in millimetres.
struct RoundInstrument {
    glm::dvec2 middle_mm;
    double radius_mm;
};
/// The square case with its rim around one.
void add_instrument_case(SolidBuilder& solid, const RoundInstrument& instrument);

/// A section of a hood across the nose: half its width, the height of its edge and of its middle. It is an
/// ellipse at a squareness of 2.
struct HoodArch {
    double z_m;
    double half_m;
    double edge_m;
    double middle_m;
    double squareness;
};
/// From a lip over the instruments forward to the windshield, smooth across and along. The outline is on the
/// surface `panel`, from its lower left corner over the top to the right; `middle` is inside it.
void add_smooth_hood(SolidBuilder& solid, const glm::dmat4& panel, std::span<const glm::dvec2> outline,
                     const glm::dvec2& middle, const Paint& paint, std::span<const HoodArch> arches);

/// A rest for the arm on a console, folded down. `front` is the middle of its front end.
void add_folded_armrest(SolidBuilder& solid, const glm::dvec2& front, const Paint& metal,
                        const Paint& cushion);

} // namespace circuit::game

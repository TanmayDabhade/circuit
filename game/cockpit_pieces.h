#pragma once

#include "engine/core/mesh_data.h"
#include "game/cockpit_layout.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_readings.h"
#include "game/solid_builder.h"

#include <cstdint>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <span>
#include <vector>

namespace circuit::game {

// Pieces of a cockpit that more than one aircraft has. They are where the F-16C has them, around an eye at
// kPilotEyeBodyM; an aircraft that is built differently moves them.

inline constexpr double kCockpitFloorM = 0.25;

/// The edge of the canopy opening, and half the width that the fuselage leaves inside.
struct TubStation {
    double z_m;
    double sill_half_m;
    double sill_height_m;
    double wall_half_m;
};
/// Side walls from the edge of the opening down to the floor, the floor, and what is behind the seat.
void add_tub(SolidBuilder& solid, std::span<const TubStation> stations);
void add_console_bodies(SolidBuilder& solid);
/// The hood over an instrument panel with this outline on Surface::kMain, from its lower left corner over the
/// top to the right.
void add_glareshield(SolidBuilder& solid, const std::vector<glm::dvec2>& outline);
/// The rim of the glass and the arms that hold it.
void add_combiner(SolidBuilder& solid, const HudGlass& glass);
/// ACES II, with a handle to pull between the legs or one at each side.
enum class SeatHandles : std::uint8_t { kCenter, kSides };
void add_seat(SolidBuilder& solid, SeatHandles handles = SeatHandles::kCenter);
/// Box and column of the stick on the right console, with the armrest behind it.
void add_side_stick_box(SolidBuilder& solid);
void add_pedal_rails(SolidBuilder& solid);
/// Black, between the instrument panel and the windshield.
struct DeckStation {
    double z_m;
    double half_m;
    double edge_height_m;
    double middle_height_m;
};
void add_deck(SolidBuilder& solid, std::span<const DeckStation> stations);

// What the glass cockpits share: two throttles, and the gear handle at the left knee.
glm::dmat4 glass_gear_hinge();
/// With a slot for each throttle: one or two.
void add_throttle_rail(SolidBuilder& solid, int throttles);
/// The slot of the gear handle and the sockets of its lights.
void add_gear_guide(SolidBuilder& solid);
core::MeshData glass_part(CockpitPart part);
PartPose glass_part_pose(CockpitPart part, const CockpitReadings& readings, double local_time_h);

/// A stick that stands between the knees, with the grip of the F-16C: that comes from the F-4, as theirs do.
core::MeshData center_stick();
PartPose center_stick_pose(const CockpitReadings& readings);

/// Everything above is built around the eye of the F-16C's pilot; `by` takes it to another aircraft.
core::MeshData moved(core::MeshData mesh, const glm::dmat4& by);
PartPose moved(PartPose pose, const glm::dmat4& by);

} // namespace circuit::game

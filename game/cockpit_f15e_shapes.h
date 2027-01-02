#pragma once

#include "engine/core/mesh_data.h"
#include "game/cockpit_fittings.h"
#include "game/cockpit_layout.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_readings.h"
#include "game/solid_builder.h"

#include <array>
#include <glm/mat4x4.hpp>

namespace circuit::game {

// The shapes of the F-15E's front cockpit, around the eye of the F-16C's pilot like those in
// cockpit_pieces.h. What was read from which picture, and what is estimated, is in docs/reference/F15E.md.

/// Where its panels are.
glm::dmat4 f15_surface(Surface surface);

/// The round instruments on Surface::kMain. Left: airspeed, attitude, altitude, and below them angle of
/// attack and climb. Right: clock, cabin altitude, fuel.
inline constexpr std::array<RoundInstrument, 8> kF15Dials{{{{-233.0, -275.0}, 22.5},
                                                           {{-183.0, -275.0}, 22.5},
                                                           {{-133.0, -275.0}, 22.5},
                                                           {{-233.0, -325.0}, 22.5},
                                                           {{-183.0, -325.0}, 22.5},
                                                           {{108.0, -275.0}, 20.5},
                                                           {{108.0, -323.0}, 20.5},
                                                           {{270.0, -280.0}, 21.5}}};

/// Everything but what stands on the panels. `glass` is the head-up display, around the same eye.
void add_f15_structure(SolidBuilder& solid, const HudGlass& glass);
/// The bow and the frame, which open with the canopy.
void add_f15_canopy(SolidBuilder& solid);

glm::dmat4 f15_gear_hinge();
core::MeshData f15_part(CockpitPart part);
PartPose f15_part_pose(CockpitPart part, const CockpitReadings& readings, double local_time_h);

} // namespace circuit::game

#pragma once

#include "engine/core/mesh_data.h"
#include "game/cockpit_fittings.h"
#include "game/cockpit_layout.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_readings.h"
#include "game/solid_builder.h"

#include <array>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>

namespace circuit::game {

// The shapes of the F/A-18C's cockpit, around the eye of the F-16C's pilot like those in cockpit_pieces.h.
// What was read from which picture, and what is estimated, is in docs/reference/F18C.md.

/// Where its panels are.
glm::dmat4 f18_surface(Surface surface);

/// The round standby instruments on Surface::kMain: middle and radius in millimetres. Attitude and radar
/// warning above, airspeed, altitude and climb below.
inline constexpr std::array<RoundInstrument, 5> kF18Standby{{{{154.0, -274.0}, 24.0},
                                                             {{214.0, -274.0}, 24.0},
                                                             {{136.0, -326.0}, 21.0},
                                                             {{184.0, -326.0}, 21.0},
                                                             {{232.0, -326.0}, 21.0}}};

/// Everything but what stands on the panels. `glass` is the head-up display, around the same eye.
void add_f18_structure(SolidBuilder& solid, const HudGlass& glass);
/// The bow and the frame, which open with the canopy.
void add_f18_canopy(SolidBuilder& solid);

glm::dmat4 f18_gear_hinge();
core::MeshData f18_part(CockpitPart part);
PartPose f18_part_pose(CockpitPart part, const CockpitReadings& readings, double local_time_h);

} // namespace circuit::game

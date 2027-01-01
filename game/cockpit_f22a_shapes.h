#pragma once

#include "engine/core/mesh_data.h"
#include "game/cockpit_layout.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_readings.h"
#include "game/solid_builder.h"

#include <glm/mat4x4.hpp>

namespace circuit::game {

// The shapes of the F-22A's cockpit, around the eye of the F-16C's pilot like those in cockpit_pieces.h.
// What was read from which picture, and what is estimated, is in docs/reference/F22A.md.

/// Where its panels are. kIcp is the control panel that stands out under the head-up display.
glm::dmat4 f22_surface(Surface surface);

/// Everything but what stands on the panels. `glass` is the head-up display, around the same eye.
void add_f22_structure(SolidBuilder& solid, const HudGlass& glass);

glm::dmat4 f22_gear_hinge();
core::MeshData f22_part(CockpitPart part);
PartPose f22_part_pose(CockpitPart part, const CockpitReadings& readings, double local_time_h);

} // namespace circuit::game

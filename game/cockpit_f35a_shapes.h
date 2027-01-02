#pragma once

#include "engine/core/mesh_data.h"
#include "game/cockpit_layout.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_readings.h"
#include "game/solid_builder.h"

#include <glm/mat4x4.hpp>

namespace circuit::game {

// The shapes of the F-35A's cockpit, around the eye of the F-16C's pilot like those in cockpit_pieces.h.
// What was read from which picture, and what is estimated, is in docs/reference/F35A.md.

/// Where its panels are. kEyebrow and kIcp, which it does not have, are on the main one.
glm::dmat4 f35_surface(Surface surface);

/// The light faces of its knobs and frames.
inline constexpr Paint kF35Gray{0.27, 0.285, 0.29, 0.0};

/// Everything but what stands on the panels.
void add_f35_structure(SolidBuilder& solid);
/// The bow and the frame, which open with the canopy.
void add_f35_canopy(SolidBuilder& solid);

glm::dmat4 f35_gear_hinge();
core::MeshData f35_part(CockpitPart part);
PartPose f35_part_pose(CockpitPart part, const CockpitReadings& readings, double local_time_h);

} // namespace circuit::game

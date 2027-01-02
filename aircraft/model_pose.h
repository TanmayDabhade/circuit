#pragma once

#include "aircraft/aircraft_definition.h"
#include "simulation/aircraft_state.h"

#include <glm/mat4x4.hpp>

namespace circuit::aircraft {

/// Takes the model file's coordinates to body axes with the aircraft origin at zero.
glm::dmat4 body_from_model(const ModelDefinition& model);

/// Rotation of one control surface about its hinge, in model coordinates, for the actuator positions in
/// `state`. Apply it on the left of the joint's resting transform (measured from the model root).
glm::dmat4 surface_rotation(const ControlSurface& surface, const simulation::AircraftState& state);

/// Rotation of one part of the landing gear about its joint, for the gear extension in `state`. Apply it like
/// surface_rotation(); a wheel's comes on top of its leg's.
glm::dmat4 gear_rotation(const GearPart& part, const simulation::AircraftState& state);

/// The same for a door of a weapon bay or the canopy, `opened` from 0, shut, to 1.
glm::dmat4 bay_rotation(const BayPart& part, double opened);

} // namespace circuit::aircraft

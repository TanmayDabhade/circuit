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

} // namespace circuit::aircraft

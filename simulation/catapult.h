#pragma once

#include "simulation/aircraft_configuration.h"
#include "simulation/aircraft_controls.h"
#include "simulation/aircraft_state.h"
#include "simulation/environment_state.h"
#include "simulation/surface_query.h"

#include <glm/vec3.hpp>

namespace circuit::simulation {

/// What a catapult does to an aircraft in one step: puts its launch bar into the shuttle, holds it back until
/// it has full throttle and free brakes, then pulls it along. Returns the acceleration in this step, given
/// that of everything else, and moves the catapult fields of the state on.
/// Only for an aircraft on its wheels.
glm::dvec3 pull_by_catapult(const AircraftConfiguration& aircraft, AircraftState& state,
                            const AircraftControls& controls, const EnvironmentState& environment,
                            const SurfaceQuery& surface, const glm::dvec3& acceleration_m_s2);

} // namespace circuit::simulation

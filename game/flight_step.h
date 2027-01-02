#pragma once

#include "simulation/aircraft_simulation.h"

namespace circuit::game {

/// Advances the aircraft one step through standard air at its present height, with this wind.
void step_in_standard_air(simulation::AircraftSimulation& aircraft,
                          const simulation::AircraftControls& controls,
                          const simulation::SurfaceQuery& ground,
                          const glm::dvec3& wind_ecef_m_s = glm::dvec3(0.0));

} // namespace circuit::game

#pragma once

#include "simulation/aircraft_simulation.h"

namespace circuit::game {

/// Advances the aircraft one step through still, standard air at its present height.
void step_in_standard_air(simulation::AircraftSimulation& aircraft,
                          const simulation::AircraftControls& controls,
                          const simulation::SurfaceQuery& ground);

} // namespace circuit::game

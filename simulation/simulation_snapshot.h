#pragma once

#include "simulation/aircraft_state.h"
#include "simulation/simulation_clock.h"

namespace circuit::simulation {

/// What presentation receives: the last two completed states, by value. A snapshot stays valid and unchanged
/// however long the renderer, audio or network code keeps it.
struct SimulationSnapshot {
    SimulationClock clock; ///< Time of `current`.
    AircraftState previous;
    AircraftState current;
};

/// The state to draw `fraction` of the way from previous to current, with fraction in [0, 1].
/// Position and actuators are linear, attitude takes the shorter great arc. Discrete fields come from
/// `current`. Presentation only: never feed the result back into the simulation.
AircraftState interpolated(const SimulationSnapshot& snapshot, double fraction);

} // namespace circuit::simulation

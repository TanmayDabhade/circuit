#pragma once

#include "simulation/aircraft_configuration.h"
#include "simulation/aircraft_state.h"

namespace circuit::simulation {

struct EngineOutput {
    double thrust_n = 0;
    double flow_kg_s = 0;
};

/// Steady output at a bounded lever position with fuel available.
EngineOutput engine_output(const AircraftConfiguration& c, double throttle, double density_kg_m3,
                           double speed_m_s);
/// Consume only available fuel and return mean thrust during the interval.
double burn_fuel(AircraftState& state, EngineOutput output, double dt_s);
double mass_kg(const AircraftConfiguration& c, const AircraftState& s);

} // namespace circuit::simulation

#include "game/flight_step.h"

#include "simulation/geodesy.h"
#include "simulation/standard_atmosphere.h"

namespace circuit::game {

void step_in_standard_air(simulation::AircraftSimulation& aircraft,
                          const simulation::AircraftControls& controls,
                          const simulation::SurfaceQuery& ground) {
    // The simulation's gravity does not weaken with height, so geometric and geopotential height are the
    // same.
    const double height_m = simulation::geodetic_from_ecef(aircraft.state().position_ecef_m).height_m;
    aircraft.step(controls, simulation::standard_atmosphere(height_m), ground);
}

} // namespace circuit::game

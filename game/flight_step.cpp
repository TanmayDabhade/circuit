#include "game/flight_step.h"

#include "simulation/geodesy.h"
#include "simulation/standard_atmosphere.h"

namespace circuit::game {

void step_in_standard_air(simulation::AircraftSimulation& aircraft,
                          const simulation::AircraftControls& controls,
                          const simulation::SurfaceQuery& ground, const glm::dvec3& wind_ecef_m_s) {
    // The simulation's gravity does not weaken with height, so geometric and geopotential height are the
    // same.
    const double height_m = simulation::geodetic_from_ecef(aircraft.state().position_ecef_m).height_m;
    simulation::EnvironmentState air = simulation::standard_atmosphere(height_m);
    air.wind_ecef_m_s = wind_ecef_m_s;
    aircraft.step(controls, air, ground);
}

} // namespace circuit::game

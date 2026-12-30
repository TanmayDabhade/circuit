#pragma once
#include "simulation/aircraft_configuration.h"
#include "simulation/aircraft_state.h"
#include "simulation/environment_state.h"

namespace circuit::simulation {

struct AirLoads {
    glm::dvec3 acceleration_m_s2{0.0};
    glm::dvec3 lift_direction{0.0};
    double lift_m_s2 = 0;
    double pressure_area_per_mass_m_s2 = 0;
    double stall_rad = 0;
    double speed_m_s = 0;
};

struct LiftCurve {
    double neutral;
    double peak;
    double stall_rad;
};

LiftCurve lift_curve(const AircraftConfiguration& config, const AircraftState& state);
double lift_coefficient(const AeroParameters& wing, LiftCurve curve, double alpha_rad);
double drag_coefficient(const AircraftConfiguration& config, const AircraftState& state, double cl,
                        double mach);
void move_flaps(const AircraftConfiguration& config, AircraftState& state, int setting, double speed_m_s,
                double dt_s);
/// Updates air angles. Accelerations and direction are in the same frame as velocity.
AirLoads air_loads(const AircraftConfiguration& config, AircraftState& state, const EnvironmentState& air,
                   double mass_kg, double gravity_m_s2);

} // namespace circuit::simulation

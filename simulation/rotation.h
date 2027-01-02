#pragma once

#include "simulation/aerodynamics.h"
#include <optional>

namespace circuit::simulation {

struct LevelTrim {
    double alpha_rad;
    double throttle;
};

/// Clean, gear-up level flight in still air. No solution below stall or beyond available thrust.
std::optional<LevelTrim> level_trim(const AircraftConfiguration& c, const EnvironmentState& air,
                                    double total_kg, double speed_m_s, double radius_m);

/// How much of the nose's wish to drop at a high angle of attack the nozzles can hold: 0 none, 1 all. Only
/// with the gear up, thrust and fuel, and least at high speed, where the air pushes hardest.
double vectoring_authority(const AircraftConfiguration& c, const AircraftState& s, double density_kg_m3,
                           double speed_m_s);

/// The highest angle of attack that full back stick holds under control. 0 without a limiter.
double controlled_alpha_rad(const AircraftConfiguration& c, const AircraftState& s, double density_kg_m3,
                            double speed_m_s);

/// The flat reference uses zero curvature and its original gravity.
void advance_rates(const AircraftConfiguration& c, AircraftState& s, const EnvironmentState& air,
                   const AirLoads& loads, const glm::dvec3& acceleration, const glm::dvec3& up,
                   double gravity_m_s2, double curvature_per_m, double dt_s, double since_liftoff_s = 3.0);

} // namespace circuit::simulation

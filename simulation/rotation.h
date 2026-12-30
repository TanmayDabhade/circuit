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

/// The flat reference uses zero curvature and its original gravity.
void advance_rates(const AircraftConfiguration& c, AircraftState& s, const EnvironmentState& air,
                   const AirLoads& loads, const glm::dvec3& acceleration, const glm::dvec3& up,
                   double gravity_m_s2, double curvature_per_m, double dt_s, double since_liftoff_s = 3.0);

} // namespace circuit::simulation

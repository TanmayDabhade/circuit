#pragma once

#include <glm/vec3.hpp>

namespace circuit::simulation {

inline constexpr double kStandardGravityM_s2 = 9.806'65;

/// The air at the aircraft for one step. Defaults are the ICAO standard atmosphere at sea level, still air.
struct EnvironmentState {
    double air_density_kg_m3 = 1.225;
    double static_pressure_pa = 101'325.0;
    double temperature_k = 288.15;
    double speed_of_sound_m_s = 340.294;
    /// Velocity of the air mass relative to the ground. Airspeed is velocity minus wind.
    glm::dvec3 wind_ecef_m_s{0.0};
};

} // namespace circuit::simulation

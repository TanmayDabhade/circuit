#include "simulation/simulation_snapshot.h"

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>

namespace circuit::simulation {

AircraftState interpolated(const SimulationSnapshot& snapshot, double fraction) {
    const AircraftState& a = snapshot.previous;
    const AircraftState& b = snapshot.current;
    const double t = std::clamp(fraction, 0.0, 1.0);

    AircraftState state = b;
    state.position_ecef_m = glm::mix(a.position_ecef_m, b.position_ecef_m, t);
    state.velocity_ecef_m_s = glm::mix(a.velocity_ecef_m_s, b.velocity_ecef_m_s, t);
    // glm::slerp flips one end when the dot product is negative, which selects the shorter arc.
    state.ecef_from_body = glm::normalize(glm::slerp(a.ecef_from_body, b.ecef_from_body, t));
    state.angular_velocity_body_rad_s =
        glm::mix(a.angular_velocity_body_rad_s, b.angular_velocity_body_rad_s, t);
    state.fuel_kg = std::lerp(a.fuel_kg, b.fuel_kg, t);
    state.elevator = std::lerp(a.elevator, b.elevator, t);
    state.aileron = std::lerp(a.aileron, b.aileron, t);
    state.rudder = std::lerp(a.rudder, b.rudder, t);
    state.throttle = std::lerp(a.throttle, b.throttle, t);
    state.gear_extension = std::lerp(a.gear_extension, b.gear_extension, t);
    return state;
}

} // namespace circuit::simulation

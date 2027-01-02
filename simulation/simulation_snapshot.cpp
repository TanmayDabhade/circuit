#include "simulation/simulation_snapshot.h"

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <numbers>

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
    state.engine_speed = std::lerp(a.engine_speed, b.engine_speed, t);
    state.gear_extension = std::lerp(a.gear_extension, b.gear_extension, t);
    state.speed_brake = std::lerp(a.speed_brake, b.speed_brake, t);
    state.hook = std::lerp(a.hook, b.hook, t);
    state.trailing_edge_flap_rad = std::lerp(a.trailing_edge_flap_rad, b.trailing_edge_flap_rad, t);
    state.leading_edge_flap_rad = std::lerp(a.leading_edge_flap_rad, b.leading_edge_flap_rad, t);
    // Cross the branch cut along the shorter arc during inverted or reverse flight.
    constexpr double kTurn = 2.0 * std::numbers::pi;
    const double delta = std::remainder(b.angle_of_attack_rad - a.angle_of_attack_rad, kTurn);
    state.angle_of_attack_rad =
        t == 1.0 ? b.angle_of_attack_rad : std::remainder(a.angle_of_attack_rad + t * delta, kTurn);
    state.sideslip_rad = std::lerp(a.sideslip_rad, b.sideslip_rad, t);
    state.load_factor = std::lerp(a.load_factor, b.load_factor, t);
    for (std::size_t i = 0; i < state.wheels.size(); ++i) {
        state.wheels[i].compression_m = std::lerp(a.wheels[i].compression_m, b.wheels[i].compression_m, t);
    }
    return state;
}

} // namespace circuit::simulation

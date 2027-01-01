#include "simulation/tire_forces.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace circuit::simulation {
namespace {
/// Of a wheel's grip that full brake uses. A locked wheel has none left to keep it straight, so anti-skid
/// systems, and pilots without one, brake a little less. The share is estimated.
constexpr double kBrakeShare = 0.9;

struct Contact {
    glm::dvec3 forward;
    glm::dvec3 right;
    double grip_n;
    double braking_n;
};
} // namespace

TireResult resolve_tires(const std::array<StrutInput, 3>& gear, const std::array<WheelSupport, 3>& support,
                         const TireParameters& p, TaxiMotion free_motion, AircraftControls controls,
                         double dt_s) {
    controls = sanitized(controls);
    const std::array<double, 3> brakes = {0, controls.brake_left, controls.brake_right};
    const glm::dvec3 inverse(1 / p.mass_kg, 1 / p.mass_kg, 1 / p.yaw_inertia_kg_m2);
    glm::dvec3 velocity(free_motion.right_m_s, free_motion.forward_m_s, free_motion.yaw_body_rad_s);
    std::array<Contact, 3> contacts{};
    for (std::size_t i = 0; i < gear.size(); ++i) {
        double steer = i == 0 ? controls.yaw * p.max_steer_rad : 0;
        const auto& arm = gear[i].arm_body_m;
        // Point velocity is v + omega x arm. Forward is body -Z.
        const glm::dvec3 right(1, 0, arm.z);
        const glm::dvec3 forward(0, 1, arm.x);
        if (i == 0 && p.free_caster) {
            // Ideal swivel follows local travel and has no commanded steer angle.
            steer = std::atan2(glm::dot(velocity, right), glm::dot(velocity, forward));
        }
        const double grip = p.grip[i] * support[i].normal_n;
        contacts[i] = {
            std::cos(steer) * forward + std::sin(steer) * right,
            std::cos(steer) * right - std::sin(steer) * forward, grip,
            std::min(grip, brakes[i] * kBrakeShare * grip + p.rolling_coefficient * support[i].normal_n)};
    }
    TireResult result;
    // P05: solve wheel velocities rather than imposing a heading rate. Each projected
    // impulse can at most cancel slip. Combined braking and steering share one friction circle.
    for (int pass = 0; pass < 64; ++pass) {
        double change_n = 0;
        const auto project = [&](const glm::dvec3& axis, double limit, double& force, double compliance) {
            const auto response = axis * inverse * dt_s;
            const double delta =
                -(glm::dot(axis, velocity) + compliance * force) / (glm::dot(axis, response) + compliance);
            const double next = std::clamp(force + delta, -limit, limit);
            velocity += response * (next - force);
            change_n = std::max(change_n, std::abs(next - force));
            force = next;
        };
        for (std::size_t i = 0; i < contacts.size(); ++i) {
            const auto& contact = contacts[i];
            auto& force = result.wheels[i];
            project(contact.forward, contact.braking_n, force.rolling_n, 0);
            const double remaining =
                std::max(0.0, contact.grip_n * contact.grip_n - force.rolling_n * force.rolling_n);
            // Finite cornering stiffness allows differential braking to create yaw.
            // Linearize slip angle near zero and regularize below walking speed.
            const double stiffness = p.cornering_per_rad * support[i].normal_n;
            if (stiffness > 0 && !(p.free_caster && i == 0)) {
                const double speed = std::max(1.0, std::abs(glm::dot(contact.forward, velocity)));
                project(contact.right, std::sqrt(remaining), force.lateral_n, speed / stiffness);
            }
        }
        if (change_n < 1e-8)
            break;
    }
    for (std::size_t i = 0; i < contacts.size(); ++i)
        result.wheels[i].slip_m_s = glm::dot(contacts[i].right, velocity);
    result.motion = {velocity.x, velocity.y, velocity.z};
    return result;
}
} // namespace circuit::simulation

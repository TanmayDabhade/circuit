#include "simulation/suspension.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <glm/geometric.hpp>

namespace circuit::simulation {

void sample_struts(std::array<StrutInput, 3>& gear, const glm::dvec3& centre_ecef_m,
                   const glm::dquat& ecef_from_body, const SurfaceQuery& surface) {
    for (auto& leg : gear) {
        const auto wheel = geodetic_from_ecef(centre_ecef_m + ecef_from_body * leg.arm_body_m);
        leg.compression_m = surface.sample(wheel).height_m - wheel.height_m;
    }
}

SuspensionResult resolve_suspension(const std::array<StrutInput, 3>& gear, GearInertia inertia,
                                    GearMotion free_motion, double dt_s) {
    // Body +Y is up. The point speed from omega x arm is -z*pitch + x*roll.
    const glm::dvec3 inverse(1 / inertia.mass_kg, 1 / inertia.pitch_kg_m2, 1 / inertia.roll_kg_m2);
    glm::dvec3 velocity(free_motion.vertical_m_s, free_motion.pitch_rad_s, free_motion.roll_body_rad_s);
    SuspensionResult result;
    std::array<glm::dvec3, 3> axes{};
    for (std::size_t i = 0; i < gear.size(); ++i) {
        const auto& arm = gear[i].arm_body_m;
        axes[i] = {1, -arm.z, arm.x};
    }
    // Projected Gauss-Seidel for backward Euler. Each impulse changes all three point speeds.
    // Removing the previous iterate before solving prevents a spring pulling on the runway.
    for (int pass = 0; pass < 32; ++pass) {
        double max_change_n = 0;
        for (std::size_t i = 0; i < gear.size(); ++i) {
            const auto& leg = gear[i];
            auto& force = result.wheels[i].normal_n;
            const auto response = inverse * axes[i] * dt_s;
            const double speed = glm::dot(axes[i], velocity - response * force);
            const double compliance = glm::dot(axes[i], response);
            const double gain = leg.stiffness_n_m * dt_s + leg.damping_n_s_m;
            const double candidate =
                (leg.stiffness_n_m * leg.compression_m - gain * speed) / (1 + gain * compliance);
            // Contact cannot apply more impulse than brings a separated point to the surface.
            const double limit = (leg.compression_m / dt_s - speed) / compliance;
            const double next = std::max(0.0, std::min(candidate, limit));
            velocity += response * (next - force);
            max_change_n = std::max(max_change_n, std::abs(next - force));
            force = next;
        }
        if (max_change_n < 1e-8)
            break;
    }
    for (std::size_t i = 0; i < gear.size(); ++i) {
        result.wheels[i].compression_m =
            std::max(0.0, gear[i].compression_m - dt_s * glm::dot(axes[i], velocity));
    }
    result.motion = {velocity.x, velocity.y, velocity.z};
    return result;
}

} // namespace circuit::simulation

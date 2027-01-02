#include "simulation/ground_reaction.h"

#include "simulation/environment_state.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace circuit::simulation {

double nose_wheel_limit_rad(const GroundRig& rig, double speed_m_s) {
    if (rig.steer_until_m_s <= 0)
        return rig.steer_limit_rad;
    if (speed_m_s >= rig.steer_until_m_s)
        return 0;
    // Estimated: what a turn may pull sideways. With full pedal at speed the nose tire would only skid.
    constexpr double kSideways_m_s2 = 0.3 * kStandardGravityM_s2;
    const double wheelbase_m = rig.struts[1].arm_body_m.z - rig.struts[0].arm_body_m.z;
    return std::min(rig.steer_limit_rad, std::atan2(kSideways_m_s2 * wheelbase_m, speed_m_s * speed_m_s));
}

GroundReaction resolve_ground_reaction(const GroundRig& rig, AircraftState& state, double mass_kg,
                                       AircraftControls controls, const SurfaceQuery& surface, double dt_s) {
    const auto& rotation = state.ecef_from_body;
    const auto centre = state.position_ecef_m + rotation * rig.centre_from_origin_body_m;
    const auto ground = surface.sample(geodetic_from_ecef(centre));
    const auto& normal = ground.normal_ecef;
    const auto nose = rotation * glm::dvec3(0, 0, -1);
    const auto side = glm::cross(nose, normal);
    // A vertical aircraft lies outside the small-angle wheel model.
    if (state.gear_extension < 1 || glm::dot(side, side) < 1e-12)
        return {};
    const auto right = glm::normalize(side);
    const auto forward = glm::cross(normal, right);
    auto legs = rig.struts;
    sample_struts(legs, centre, rotation, surface);
    const auto& inertia = rig.inertia_kg_m2;
    auto& omega = state.angular_velocity_body_rad_s;
    // Tires slip and struts close against the ground, which itself moves if it is a deck.
    const auto velocity = state.velocity_ecef_m_s - ground.velocity_ecef_m_s +
                          rotation * glm::cross(omega, rig.centre_from_origin_body_m);
    const auto vertical = resolve_suspension(legs, {mass_kg, inertia.x, inertia.z},
                                             {glm::dot(velocity, normal), omega.x, omega.z}, dt_s);
    if (std::none_of(vertical.wheels.begin(), vertical.wheels.end(),
                     [](const WheelSupport& w) { return w.normal_n > 0; }))
        return {};
    const TireParameters tires{
        mass_kg,  inertia.y,      state.nose_wheel_rad, rig.rolling_coefficient, rig.cornering_per_rad,
        rig.grip, rig.free_caster};
    const auto planar =
        resolve_tires(legs, vertical.wheels, tires,
                      {glm::dot(velocity, right), glm::dot(velocity, forward), omega.y}, controls, dt_s);
    omega = {vertical.motion.pitch_rad_s, planar.motion.yaw_body_rad_s, vertical.motion.roll_body_rad_s};
    state.velocity_ecef_m_s = ground.velocity_ecef_m_s + normal * vertical.motion.vertical_m_s +
                              right * planar.motion.right_m_s + forward * planar.motion.forward_m_s -
                              rotation * glm::cross(omega, rig.centre_from_origin_body_m);
    return {vertical.wheels, planar.wheels, true};
}
} // namespace circuit::simulation

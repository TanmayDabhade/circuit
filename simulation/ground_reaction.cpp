#include "simulation/ground_reaction.h"

#include <algorithm>
#include <glm/geometric.hpp>

namespace circuit::simulation {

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
        mass_kg,  inertia.y,      rig.steer_limit_rad, rig.rolling_coefficient, rig.cornering_per_rad,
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

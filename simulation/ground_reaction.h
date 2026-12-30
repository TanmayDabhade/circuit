#pragma once

#include "simulation/aircraft_state.h"
#include "simulation/tire_forces.h"

namespace circuit::simulation {

/// Fixed tricycle geometry. Arms point from the mass centre to the unloaded tire bottoms.
/// Inertia components are about the body axes, in x, y, z order.
struct GroundRig {
    std::array<StrutInput, 3> struts;
    glm::dvec3 centre_from_origin_body_m;
    glm::dvec3 inertia_kg_m2;
    double steer_limit_rad;
    double rolling_coefficient;
    double cornering_per_rad;
    std::array<double, 3> grip;
    bool free_caster = false;
};

struct GroundReaction {
    std::array<WheelSupport, 3> support{};
    std::array<TireForce, 3> tires{};
    bool supported = false;
};

/// Resolve a gear-down contact after external forces and before integrating position and attitude.
/// Geometry and velocities refer to the existing aircraft origin. Returns per-wheel telemetry.
/// Assumes all tires use the same local ground plane orientation, with independently sampled heights.
GroundReaction resolve_ground_reaction(const GroundRig& rig, AircraftState& state, double mass_kg,
                                       AircraftControls controls, const SurfaceQuery& surface, double dt_s);

} // namespace circuit::simulation

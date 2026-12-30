#pragma once

#include "simulation/surface_query.h"

#include <array>
#include <glm/vec3.hpp>

namespace circuit::simulation {

/// Positive compression closes the strut. Positive speed moves away from the ground.
/// Strut points are measured from the mass centre in body axes.
struct StrutInput {
    glm::dvec3 arm_body_m{0.0};
    double compression_m = 0;
    double stiffness_n_m = 0;
    double damping_n_s_m = 0;
};

/// Sample unloaded tire contact points at their own latitude and longitude. Negative compression
/// is the air gap. The caller supplies the mass centre, including any offset from the model origin.
void sample_struts(std::array<StrutInput, 3>& gear, const glm::dvec3& centre_ecef_m,
                   const glm::dquat& ecef_from_body, const SurfaceQuery& surface);

struct GearMotion {
    double vertical_m_s = 0;
    double pitch_rad_s = 0;
    double roll_body_rad_s = 0; // positive left wing down
};

struct GearInertia {
    double mass_kg;
    double pitch_kg_m2;
    double roll_kg_m2;
};

struct WheelSupport {
    double compression_m = 0;
    double normal_n = 0;
};

struct SuspensionResult {
    GearMotion motion;
    std::array<WheelSupport, 3> wheels{};
};

/// Nose, left main, right main. Solve after external impulses, in a runway-aligned frame.
/// Positive inertia and timestep, nonnegative spring and damping coefficients.
SuspensionResult resolve_suspension(const std::array<StrutInput, 3>& gear, GearInertia inertia,
                                    GearMotion free_motion, double dt_s);

} // namespace circuit::simulation

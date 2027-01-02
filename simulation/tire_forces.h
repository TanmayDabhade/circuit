#pragma once

#include "simulation/aircraft_controls.h"
#include "simulation/suspension.h"

namespace circuit::simulation {

struct TaxiMotion {
    double right_m_s = 0;
    double forward_m_s = 0;
    double yaw_body_rad_s = 0; ///< Positive turns left about body +Y.
};

struct TireForce {
    double rolling_n = 0; ///< Along the wheel's forward direction.
    double lateral_n = 0; ///< Toward the wheel's right.
    double slip_m_s = 0;  ///< Residual sideways contact speed.
};

struct TireResult {
    TaxiMotion motion;
    std::array<TireForce, 3> wheels{};
};

struct TireParameters {
    double mass_kg{};
    double yaw_inertia_kg_m2{};
    double nose_wheel_rad{}; ///< Positive turns right.
    double rolling_coefficient{};
    double cornering_per_rad{}; ///< Lateral stiffness divided by normal load.
    std::array<double, 3> grip{};
    bool free_caster = false;
};

/// Begin with runway-frame velocities after external forces. Each main brake acts independently, and when
/// full takes nine tenths of the grip, so that the wheel still holds sideways. Positive mass, inertia and
/// timestep. Grip coefficients are nonnegative.
TireResult resolve_tires(const std::array<StrutInput, 3>& gear, const std::array<WheelSupport, 3>& support,
                         const TireParameters& parameters, TaxiMotion free_motion, AircraftControls controls,
                         double dt_s);

} // namespace circuit::simulation

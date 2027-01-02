#pragma once

#include <glm/vec3.hpp>
#include <vector>

namespace circuit::simulation {

struct FlapSetting {
    double angle_rad = 0.0;
    double limit_m_s = 0.0; ///< Zero for the retracted setting.
};

struct AeroParameters {
    double area_m2 = 0.0;
    double aspect_ratio = 0.0;
    double oswald = 0.0;
    double cl_zero = 0.0;
    double cl_alpha_per_rad = 0.0;
    double cl_max = 0.0;
    double post_stall_per_rad = 0.0;
    double cd_zero = 0.0;
    double cd_gear = 0.0;
    double cd_hook = 0.0;
    double wave_peak = 0.0;
    double wave_tail = 0.0;
    double side_force = 0.0;
};

struct SpeedBrakeParameters {
    double cd = 0.0;            ///< Added drag coefficient when open as far as it goes in the air.
    double travel_time_s = 0.0; ///< From shut to open.
    /// How far it opens with the gear down, until the nose wheel is on the ground. 1 if nothing limits it.
    double gear_down_share = 1.0;
};

struct HookParameters {
    /// The end of the hook from the aircraft origin in body axes, with the hook down.
    glm::dvec3 tip_body_m{0.0};
    double travel_time_s = 0.0;
};

struct FlapParameters {
    std::vector<FlapSetting> settings;
    int takeoff_setting = 0;
    bool automatic = false;
    double gear_angle_rad = 0.0;
    double cl_per_rad = 0.0;
    double cl_max_per_rad = 0.0;
    double cd_per_rad = 0.0;
};

struct GearParameters {
    double limit_m_s = 0.0;
    double mu_paved = 0.0;
    double mu_rough = 0.0;
    double scrub_per_s = 0.0;
    double braking_m_s2 = 0.0;
    double steering_rad_s = 0.0;
    double max_pitch_rad = 0.0;
};

struct ResponseParameters {
    double pitch_rad_s = 0.0;
    double roll_rad_s = 0.0;
    double yaw_rad_s = 0.0;
    double reference_m_s = 0.0;
    double min_g = 0.0;
    double max_g = 0.0;
    double alpha_limit_rad = 0.0;
    double vne_m_s = 0.0;
    double approach_m_s = 0.0;
};

/// A nozzle that turns up and down with the stick.
struct VectoringParameters {
    double angle_rad = 0.0; ///< At full stick.
    double arm_m = 0.0;     ///< From the centre of mass back to the hinge of the nozzle.
    double alpha_limit_rad =
        0.0; ///< Angle of attack that the pilot can reach while the nozzles hold the nose.
};

struct JetParameters {
    double dry_thrust_n = 0.0;
    double wet_thrust_n = 0.0;
    double dry_tsfc_kg_per_n_s = 0.0;
    double wet_tsfc_kg_per_n_s = 0.0;
};

struct PistonParameters {
    double power_w = 0.0;
    double static_thrust_n = 0.0;
    double efficiency = 0.0;
    double bsfc_kg_per_j = 0.0;
    double stability_per_s = 0.0;
    double trim_m_s = 0.0;
    double propeller_diameter_m = 0;
    double reference_rpm = 0;
    double climb_efficiency = 0;
};

} // namespace circuit::simulation

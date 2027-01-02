#include "simulation/aerodynamics.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>

namespace circuit::simulation {

// flight.rs lift_coeff, flap_coeffs and stall_alpha at 42b3ad2. Slopes are per radian at runtime.
LiftCurve lift_curve(const AircraftConfiguration& c, const AircraftState& s) {
    const double neutral = c.aero.cl_zero + s.trailing_edge_flap_rad * c.flaps.cl_per_rad;
    const double peak = c.aero.cl_max + s.trailing_edge_flap_rad * c.flaps.cl_max_per_rad +
                        0.2 * s.leading_edge_flap_rad / glm::radians(25.0);
    return {neutral, peak, (peak - neutral) / c.aero.cl_alpha_per_rad};
}

double lift_coefficient(const AeroParameters& wing, LiftCurve curve, double alpha_rad) {
    const double negative_peak = -0.8 * wing.cl_max;
    const double negative_stall_rad = (negative_peak - curve.neutral) / wing.cl_alpha_per_rad;
    if (alpha_rad > curve.stall_rad)
        return std::max(curve.peak - (alpha_rad - curve.stall_rad) * wing.post_stall_per_rad, 0.6);
    if (alpha_rad < negative_stall_rad)
        return std::min(negative_peak + (negative_stall_rad - alpha_rad) * wing.post_stall_per_rad, -0.6);
    return curve.neutral + wing.cl_alpha_per_rad * alpha_rad;
}

double drag_coefficient(const AircraftConfiguration& c, const AircraftState& s, double cl, double mach) {
    const auto& wing = c.aero;
    // flight.rs wave_drag and drag_coeff.
    const double rise = std::clamp((mach - 0.85) / 0.25, 0.0, 1.0);
    const double wave =
        std::lerp(wing.wave_peak * rise * rise, wing.wave_tail, std::clamp((mach - 1.1) / 0.5, 0.0, 1.0));
    const double gear = c.retractable_gear ? s.gear_extension * wing.cd_gear : 0;
    const double hook = c.hook ? s.hook * wing.cd_hook : 0;
    const double speed_brake = c.speed_brake ? s.speed_brake * c.speed_brake->cd : 0;
    return wing.cd_zero + gear + hook + speed_brake + c.flaps.cd_per_rad * s.trailing_edge_flap_rad +
           cl * cl / (std::numbers::pi * wing.oswald * wing.aspect_ratio) + wave;
}

void move_flaps(const AircraftConfiguration& c, AircraftState& s, int setting, double speed_m_s,
                double dt_s) {
    const auto& flaps = c.flaps;
    if (flaps.settings.empty())
        return;
    const auto index = std::min(static_cast<std::size_t>(std::max(setting, 0)), flaps.settings.size() - 1);
    const auto selected = flaps.settings[index];
    double trailing_rad = selected.angle_rad;
    double leading_rad = 0;
    if (flaps.automatic) {
        const double alpha_rad = s.on_ground ? 0 : std::max(s.angle_of_attack_rad, 0.0);
        const bool deployed = index > 0 && speed_m_s <= selected.limit_m_s;
        const double gear_rad = flaps.gear_angle_rad * s.gear_extension;
        const double manoeuvre_rad =
            speed_m_s < 250.0 * 1852 / 3600
                ? std::clamp((alpha_rad - glm::radians(2.0)) * 1.2, 0.0, glm::radians(8.0))
                : 0;
        trailing_rad = std::max(deployed ? selected.angle_rad : manoeuvre_rad, gear_rad);
        const double minimum_rad = deployed || gear_rad > glm::radians(1.0) ? glm::radians(12.0) : 0;
        leading_rad = std::clamp((alpha_rad - glm::radians(3.0)) * 1.5, minimum_rad, glm::radians(25.0));
    }
    const auto advance = [dt_s](double& current, double target, double rate_rad_s) {
        const double limit = dt_s * rate_rad_s;
        current += std::clamp(target - current, -limit, limit);
    };
    advance(s.trailing_edge_flap_rad, trailing_rad, glm::radians(flaps.automatic ? 15.0 : 6.0));
    advance(s.leading_edge_flap_rad, leading_rad, glm::radians(20.0));
}

AirLoads air_loads(const AircraftConfiguration& c, AircraftState& s, const EnvironmentState& air,
                   double mass_kg, double gravity_m_s2) {
    AirLoads result;
    const auto velocity = s.velocity_ecef_m_s - air.wind_ecef_m_s;
    const double speed = glm::length(velocity);
    result.speed_m_s = speed;
    const auto curve = lift_curve(c, s);
    result.stall_rad = curve.stall_rad;
    if (speed < 1e-8) {
        s.angle_of_attack_rad = 0;
        s.sideslip_rad = 0;
        return result;
    }
    const auto up = s.ecef_from_body * glm::dvec3(0, 1, 0);
    const auto right = s.ecef_from_body * glm::dvec3(1, 0, 0);
    const auto forward = s.ecef_from_body * glm::dvec3(0, 0, -1);
    const double axial = glm::dot(forward, velocity);
    s.angle_of_attack_rad = std::atan2(-glm::dot(up, velocity), axial);
    s.sideslip_rad = std::atan2(glm::dot(right, velocity), std::max(axial, 1.0));
    const auto flow = velocity / speed;
    // N06: a vertical flow has no unique projected up direction. Suppress lift at the singularity.
    const auto normal = glm::cross(flow, glm::cross(up, flow));
    const double length = glm::length(normal);
    if (length > 1e-8)
        result.lift_direction = normal / length;
    const double scale = 0.5 * air.air_density_kg_m3 * speed * speed * c.aero.area_m2 / mass_kg;
    result.pressure_area_per_mass_m_s2 = scale;
    if (scale <= 0)
        return result;
    double lift = scale * lift_coefficient(c.aero, curve, s.angle_of_attack_rad);
    if (std::holds_alternative<JetParameters>(c.engine)) {
        lift = std::clamp(lift, c.response.min_g * gravity_m_s2, c.response.max_g * gravity_m_s2);
    }
    result.lift_m_s2 = length > 1e-8 ? lift : 0;
    double drag = scale * drag_coefficient(c, s, lift / scale, speed / air.speed_of_sound_m_s);
    if (c.vectoring && s.angle_of_attack_rad > curve.stall_rad) {
        // Beyond the stall the force of the wing stands at right angles to it, as on a flat plate, and brakes
        // hard. Only an aircraft that can stay there needs this; the others keep the drag of their reference.
        const double plate = lift * std::tan(std::min(s.angle_of_attack_rad, glm::radians(75.0)));
        const double x = std::clamp((s.angle_of_attack_rad - curve.stall_rad) / 0.15, 0.0, 1.0);
        drag = std::lerp(drag, std::max(drag, plate), x);
    }
    const double side = scale * c.aero.side_force * std::sin(s.sideslip_rad);
    result.acceleration_m_s2 = result.lift_direction * result.lift_m_s2 - flow * drag - right * side;
    return result;
}

} // namespace circuit::simulation

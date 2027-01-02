#include "simulation/rotation.h"
#include "simulation/propulsion.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <numeric>
#include <variant>

namespace circuit::simulation {

std::optional<LevelTrim> level_trim(const AircraftConfiguration& c, const EnvironmentState& air,
                                    double total_kg, double speed_m_s, double radius_m) {
    if (!(speed_m_s > 0 && radius_m > 0 && total_kg > 0 && c.aero.area_m2 > 0 && air.air_density_kg_m3 > 0 &&
          air.speed_of_sound_m_s > 0))
        return std::nullopt;
    AircraftState clean;
    clean.gear_extension = 0;
    const auto curve = lift_curve(c, clean);
    const double scale = 0.5 * air.air_density_kg_m3 * speed_m_s * speed_m_s * c.aero.area_m2;
    const double weight_n = total_kg * (kStandardGravityM_s2 - speed_m_s * speed_m_s / radius_m);
    const auto drag = [&](double alpha_rad) {
        return scale * drag_coefficient(c, clean, lift_coefficient(c.aero, curve, alpha_rad),
                                        speed_m_s / air.speed_of_sound_m_s);
    };
    // Resolve the vertical component of the thrust required to balance drag.
    const auto residual = [&](double alpha_rad) {
        return scale * lift_coefficient(c.aero, curve, alpha_rad) + drag(alpha_rad) * std::tan(alpha_rad) -
               weight_n;
    };
    double low = -c.aero.cl_zero / c.aero.cl_alpha_per_rad;
    double high = std::min(curve.stall_rad, 1.5);
    if (c.response.alpha_limit_rad > 0)
        high = std::min(high, c.response.alpha_limit_rad);
    if (residual(low) > 0 || residual(high) < 0)
        return std::nullopt;
    for (int i = 0; i < 55; ++i) {
        const double mid = std::midpoint(low, high);
        if (residual(mid) > 0)
            high = mid;
        else
            low = mid;
    }
    const double required_n = drag(high) / std::cos(high);
    const auto thrust = [&](double lever) {
        return engine_output(c, lever, air.air_density_kg_m3, speed_m_s).thrust_n;
    };
    if (thrust(1) < required_n)
        return std::nullopt;
    double idle = 0, full = 1;
    for (int i = 0; i < 55; ++i) {
        const double mid = std::midpoint(idle, full);
        if (thrust(mid) > required_n)
            full = mid;
        else
            idle = mid;
    }
    return LevelTrim{high, full};
}

namespace {
/// Moment of the nozzles at full stick, N m.
double vectored_moment_n_m(const AircraftConfiguration& c, const AircraftState& s, double density_kg_m3,
                           double speed_m_s) {
    if (!c.vectoring || s.fuel_kg <= 0)
        return 0;
    return engine_output(c, s.throttle, density_kg_m3, speed_m_s).thrust_n *
           std::sin(c.vectoring->angle_rad) * c.vectoring->arm_m;
}
} // namespace

double vectoring_authority(const AircraftConfiguration& c, const AircraftState& s, double density_kg_m3,
                           double speed_m_s) {
    if (!c.vectoring || s.gear_extension > 0 || s.on_ground)
        return 0;
    // Estimated: the coefficient of the moment that lowers the nose of a fighter far beyond the stall, after
    // what its tail can hold, referred to the mean chord.
    constexpr double kNoseDown = 0.25;
    const double chord_m = std::sqrt(c.aero.area_m2 / c.aero.aspect_ratio);
    const double air_n_m = 0.5 * density_kg_m3 * speed_m_s * speed_m_s * c.aero.area_m2 * chord_m * kNoseDown;
    const double moment_n_m = vectored_moment_n_m(c, s, density_kg_m3, speed_m_s);
    if (moment_n_m <= 0)
        return 0;
    // Below half of what it takes the flight control system stays below the stall, where the wing turns best.
    const double x = std::clamp((moment_n_m / std::max(air_n_m, 1.0) - 0.5) / 0.5, 0.0, 1.0);
    return x * x * (3 - 2 * x);
}

double controlled_alpha_rad(const AircraftConfiguration& c, const AircraftState& s, double density_kg_m3,
                            double speed_m_s) {
    const double wing = std::min(c.response.alpha_limit_rad, lift_curve(c, s).stall_rad);
    if (!c.vectoring || wing <= 0)
        return wing;
    return std::lerp(wing, std::max(wing, c.vectoring->alpha_limit_rad),
                     vectoring_authority(c, s, density_kg_m3, speed_m_s));
}

namespace {
double piston_trim(const AircraftConfiguration& c, const AircraftState& s, const PistonParameters& piston,
                   double gravity_m_s2) {
    const double full = c.flaps.settings.empty() ? 0 : c.flaps.settings.back().angle_rad;
    const double ratio = full > 0 ? std::clamp(s.trailing_edge_flap_rad / full, 0.0, 1.0) : 0;
    const double speed = std::lerp(piston.trim_m_s, c.response.approach_m_s, ratio);
    const double cl = 2 * mass_kg(c, s) * gravity_m_s2 / (1.225 * speed * speed * c.aero.area_m2);
    return (cl - lift_curve(c, s).neutral) / c.aero.cl_alpha_per_rad;
}

double jet_compensation(const AircraftConfiguration& c, const AircraftState& s, const AirLoads& loads,
                        const glm::dvec3& acceleration, const glm::dvec3& up, double vertical_m_s,
                        double gravity_m_s2, double curvature_per_m) {
    const double speed = loads.speed_m_s;
    const double slope = loads.pressure_area_per_mass_m_s2 * c.aero.cl_alpha_per_rad;
    if (speed < 1 || slope <= 0)
        return 0;
    const auto right = s.ecef_from_body * glm::dvec3(1, 0, 0);
    const auto canopy = s.ecef_from_body * glm::dvec3(0, 1, 0);
    const double bank = std::abs(std::atan2(-glm::dot(up, right), glm::dot(up, canopy)));
    const double authority = std::max(1 - std::abs(s.elevator) / 0.3, 0.0);
    const double blend = std::clamp((bank - 0.09) / 0.35, 0.0, 1.0);
    const double cos_path = std::sqrt(std::max(0.0, 1 - vertical_m_s * vertical_m_s / (speed * speed)));
    const double target = std::min(2.5, cos_path / std::max(std::cos(bank), 0.05));
    double correction = std::clamp(3 * (target * gravity_m_s2 - loads.lift_m_s2) / slope, -0.5, 0.5);
    if (correction > 0)
        correction *= std::clamp((loads.stall_rad - 0.035 - s.angle_of_attack_rad) / 0.05, 0.0, 1.0);
    const double turn = glm::dot(acceleration, loads.lift_direction) / speed + correction;
    // At wings level follow the rotating local horizon and unload residual normal acceleration.
    // The flat regression model has neither horizon transport nor this trim feedback.
    double trim = 0;
    if (curvature_per_m > 0 && speed > 0.5 * c.response.reference_m_s) {
        const double transport = speed * curvature_per_m * cos_path;
        const double normal = glm::dot(acceleration, loads.lift_direction) + transport * speed;
        trim = -transport - std::clamp(3 * normal / slope, -0.25, 0.25);
    }
    return authority * std::clamp((1.92 - bank) / 0.35, 0.0, 1.0) * std::lerp(trim, turn, blend);
}
} // namespace

// flight.rs step_air at 42b3ad2 uses pilot signs. Convert once at the body-rate boundary.
void advance_rates(const AircraftConfiguration& c, AircraftState& s, const EnvironmentState& air,
                   const AirLoads& loads, const glm::dvec3& acceleration, const glm::dvec3& up,
                   double gravity_m_s2, double curvature_per_m, double dt_s, double since_liftoff_s) {
    const auto& r = c.response;
    const double speed = loads.speed_m_s;
    const double eff =
        std::clamp(speed / r.reference_m_s, 0.12, 1.5) * (0.4 + 0.6 * air.air_density_kg_m3 / 1.225);
    const double alpha = s.angle_of_attack_rad;
    const double beta = s.sideslip_rad;
    double pitch = s.elevator * r.pitch_rad_s * eff;
    double roll = s.aileron * r.roll_rad_s * std::min(eff, 1.0);
    double yaw = (s.rudder * r.yaw_rad_s + 2.2 * beta) * eff;
    if (const auto* piston = std::get_if<PistonParameters>(&c.engine)) {
        pitch += glm::dot(acceleration, loads.lift_direction) / std::max(speed, 0.5) -
                 eff * piston->stability_per_s * (alpha - piston_trim(c, s, *piston, gravity_m_s2));
        roll += 0.1 * s.rudder * eff;
        if (alpha > loads.stall_rad)
            roll += std::clamp(40 * beta * (alpha - loads.stall_rad), -1.5, 1.5);
        yaw -= 0.08 * s.aileron * eff;
    } else {
        roll += 0.07 * s.rudder * eff;
        constexpr double kDamping_per_s = 7; // As the gain below: what the air takes from a pitch rate.
        const double held =
            vectoring_authority(c, s, air.air_density_kg_m3, speed) * std::max(s.elevator, 0.0);
        if (c.vectoring && c.ground_rig && s.gear_extension <= 0)
            pitch += s.elevator * vectored_moment_n_m(c, s, air.air_density_kg_m3, speed) /
                     c.ground_rig->inertia_kg_m2.x / kDamping_per_s;
        pitch += jet_compensation(c, s, loads, acceleration, up,
                                  glm::dot(s.velocity_ecef_m_s - air.wind_ecef_m_s, up), gravity_m_s2,
                                  curvature_per_m);
        // P09: a configured limit above stall cannot protect the wing.
        double limit = r.alpha_limit_rad;
        if (curvature_per_m > 0 && limit > 0)
            limit = controlled_alpha_rad(c, s, air.air_density_kg_m3, speed);
        if (pitch > 0 && limit > 0)
            pitch *= std::clamp((limit - alpha) / 0.08, 0.0, 1.0);
        if (pitch < 0)
            pitch *= std::clamp((alpha + 0.3) / 0.1, 0.0, 1.0);
        if (pitch > 0)
            pitch *= std::clamp((r.max_g - s.load_factor) / 0.8, 0.0, 1.0);
        if (std::abs(alpha) > loads.stall_rad)
            pitch -= (1 - held) * std::copysign(3.5 * (std::abs(alpha) - loads.stall_rad), alpha);
        if (eff < 0.6)
            pitch -= (1 - held) * 2.5 * alpha * (0.6 - eff);
    }
    // flight.rs step_air eases the pitch gain for the first three seconds off the runway.
    double gain = 7;
    if (since_liftoff_s < 3) {
        const double x = std::clamp(since_liftoff_s / 3, 0.0, 1.0);
        const double blend = x * x * (3 - 2 * x);
        const double limit = 0.182 + 1.5 * r.pitch_rad_s * blend;
        pitch = std::clamp(pitch, -limit, limit);
        gain = 2.5 + 4.5 * blend;
    }
    auto& rate = s.angular_velocity_body_rad_s;
    rate.x = std::lerp(rate.x, pitch, std::min(gain * dt_s, 1.0));
    rate.y = std::lerp(rate.y, -yaw, std::min(4 * dt_s, 1.0));
    rate.z = std::lerp(rate.z, -roll, std::min(9 * dt_s, 1.0));
}
} // namespace circuit::simulation

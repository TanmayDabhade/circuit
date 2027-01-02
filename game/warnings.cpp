#include "game/warnings.h"

#include "simulation/aerodynamics.h"
#include "simulation/geodesy.h"
#include "simulation/propulsion.h"
#include "simulation/rotation.h"
#include "simulation/standard_atmosphere.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <limits>
#include <variant>

namespace circuit::game {
namespace {

constexpr double kLookAheadS = 6.0;
constexpr double kSeaLevelDensity = 1.225;

/// The limit of the smallest setting that reaches the present angle. Fully retracted there is none.
double flap_limit_m_s(const simulation::FlapParameters& flaps, double angle_rad) {
    constexpr double kRetractedRad = 0.001;
    double limit = std::numeric_limits<double>::infinity();
    double nearest_rad = std::numeric_limits<double>::infinity();
    for (const simulation::FlapSetting& setting : flaps.settings) {
        if (angle_rad > kRetractedRad && setting.limit_m_s > 0.0 &&
            setting.angle_rad >= angle_rad - kRetractedRad && setting.angle_rad < nearest_rad) {
            nearest_rad = setting.angle_rad;
            limit = setting.limit_m_s;
        }
    }
    return limit;
}

} // namespace

std::string_view describe(Warning warning) {
    switch (warning) {
    case Warning::kStall:
        return "STALL: lower the nose and add power";
    case Warning::kPullUp:
        return "PULL UP: high ground ahead";
    case Warning::kRoll:
        return "ROLL: level the wings, you are low";
    case Warning::kOverG:
        return "OVER-G: ease the stick";
    case Warning::kOverspeed:
        return "OVERSPEED: reduce power and raise the nose";
    case Warning::kGear:
        return "GEAR: lower the landing gear";
    case Warning::kSinkRate:
        return "SINK RATE: raise the nose and add power";
    case Warning::kWings:
        return "WINGS: level the wings";
    case Warning::kFlaps:
        return "FLAPS: slow down or retract them";
    }
    return "WARNING";
}

FlightSituation situation(const simulation::AircraftSimulation& aircraft,
                          const simulation::SurfaceQuery& ground, bool has_flown,
                          const glm::dvec3& wind_ecef_m_s) {
    const simulation::AircraftState& state = aircraft.state();
    const simulation::AircraftConfiguration& type = aircraft.configuration();
    const simulation::GeodeticPosition position = simulation::geodetic_from_ecef(state.position_ecef_m);
    const simulation::LocalFrame here(position);
    const double density = simulation::standard_atmosphere(position.height_m).air_density_kg_m3;
    const simulation::LiftCurve lift = simulation::lift_curve(type, state);
    const glm::dvec3 right = here.vector_to_local(state.ecef_from_body * glm::dvec3(1.0, 0.0, 0.0));
    const glm::dvec3 roof = here.vector_to_local(state.ecef_from_body * glm::dvec3(0.0, 1.0, 0.0));
    const double below_m = ground.sample(position).height_m;
    const simulation::GeodeticPosition ahead =
        simulation::geodetic_from_ecef(state.position_ecef_m + state.velocity_ecef_m_s * kLookAheadS);

    FlightSituation now;
    now.on_ground = state.on_ground;
    now.has_flown = has_flown;
    now.jet = std::holds_alternative<simulation::JetParameters>(type.engine);
    now.angle_of_attack_rad = state.angle_of_attack_rad;
    now.stall_angle_rad = lift.stall_rad;
    now.speed_m_s = glm::length(state.velocity_ecef_m_s - wind_ecef_m_s);
    now.stall_speed_m_s =
        std::sqrt(2.0 * simulation::mass_kg(type, state) * simulation::kStandardGravityM_s2 /
                  (density * type.aero.area_m2 * lift.peak));
    // Nozzles that hold the nose beyond the stall leave the pilot in control: nothing to warn of until the
    // limit.
    const double controlled_rad = simulation::controlled_alpha_rad(type, state, density, now.speed_m_s);
    if (type.vectoring && controlled_rad > lift.stall_rad) {
        now.stall_angle_rad = 1.15 * controlled_rad;
        now.stall_speed_m_s = 0.0;
    }
    now.equivalent_speed_m_s = now.speed_m_s * std::sqrt(density / kSeaLevelDensity);
    now.never_exceed_m_s = type.response.vne_m_s;
    now.flap_limit_m_s = flap_limit_m_s(type.flaps, state.trailing_edge_flap_rad);
    now.load_factor = state.load_factor;
    now.max_g = type.response.max_g;
    now.min_g = type.response.min_g;
    now.bank_rad = std::atan2(-right.y, roof.y);
    now.climb_m_s = here.vector_to_local(state.velocity_ecef_m_s).y;
    now.height_m = position.height_m - type.origin_height_m - below_m;
    now.ground_rise_m = ground.sample(ahead).height_m - below_m;
    now.gear_extension = state.gear_extension;
    return now;
}

std::optional<Warning> warning(const FlightSituation& now) {
    if (now.on_ground) {
        return std::nullopt;
    }
    const double bank_rad = std::abs(now.bank_rad);
    if (now.angle_of_attack_rad > 0.92 * now.stall_angle_rad || now.speed_m_s < 1.05 * now.stall_speed_m_s) {
        return Warning::kStall;
    }
    if (now.ground_rise_m > 25.0 && now.height_m - now.ground_rise_m < 60.0) {
        return Warning::kPullUp;
    }
    if (now.height_m < 60.0 && bank_rad > glm::radians(100.0)) {
        return Warning::kRoll;
    }
    if (now.load_factor > now.max_g - (now.jet ? 0.5 : 0.0) || now.load_factor < now.min_g) {
        return Warning::kOverG;
    }
    if (now.equivalent_speed_m_s > now.never_exceed_m_s) {
        return Warning::kOverspeed;
    }
    if (now.has_flown && now.height_m < 55.0 && now.climb_m_s < 0.0 && now.gear_extension < 1.0) {
        return Warning::kGear;
    }
    if (now.height_m < 18.0 && now.climb_m_s < -7.0) {
        return Warning::kSinkRate;
    }
    if (now.height_m < 12.0 && bank_rad > glm::radians(20.0)) {
        return Warning::kWings;
    }
    if (!now.jet && now.equivalent_speed_m_s > now.flap_limit_m_s) {
        return Warning::kFlaps;
    }
    return std::nullopt;
}

} // namespace circuit::game

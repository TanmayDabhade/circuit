#include "game/cockpit_readings.h"

#include "game/panel.h"
#include "simulation/geodesy.h"
#include "simulation/propulsion.h"
#include "simulation/standard_atmosphere.h"
#include "world/approach_guidance.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace circuit::game {
namespace {

constexpr double kKnotsPerMeterPerSecond = 3600.0 / 1852.0;
constexpr double kPoundsPerKilogram = 1.0 / 0.45359237;
constexpr double kMilitaryPower = 0.9; ///< Above this engine_output() adds reheat.

/// The cabin follows the outside to 8,000 ft, stays there to 23,000 ft and is then kept 5 psi above the
/// outside: the schedule of the F-16 flight manual. The last part is a straight line here.
double cabin_altitude(double altitude_ft) {
    if (altitude_ft < 23'000.0) {
        return std::min(altitude_ft, 8000.0);
    }
    return 8000.0 + (altitude_ft - 23'000.0) * 0.5;
}

} // namespace

HandPositions HandPositions::at(const simulation::AircraftControls& controls) {
    return {controls.pitch,
            controls.roll,
            controls.yaw,
            controls.throttle,
            controls.brake_left,
            controls.brake_right,
            controls.gear_down ? 1.0 : 0.0};
}

void HandPositions::follow(const simulation::AircraftControls& controls, double elapsed_s) {
    // Full travel in a fifth of a second, the gear handle in a third.
    constexpr double kTravelsPerSecond = 5.0;
    constexpr double kGearHandlePerSecond = 3.0;
    const auto move = [&](double& hand, double target, double rate) {
        hand += std::clamp(target - hand, -rate * elapsed_s, rate * elapsed_s);
    };
    const HandPositions target = at(controls);
    move(pitch, target.pitch, kTravelsPerSecond);
    move(roll, target.roll, kTravelsPerSecond);
    move(yaw, target.yaw, kTravelsPerSecond);
    move(throttle, target.throttle, kTravelsPerSecond);
    move(brake_left, target.brake_left, kTravelsPerSecond);
    move(brake_right, target.brake_right, kTravelsPerSecond);
    move(gear_handle, target.gear_handle, kGearHandlePerSecond);
}

RunwaySight runway_sight(const simulation::AircraftState& state,
                         const simulation::GeodeticPosition& threshold, double heading_rad, double length_m,
                         double width_m) {
    // docs/reference/AIRPORT_LIGHTS.md, "Instrument landing system".
    constexpr double kHalfWidthAtThresholdM = 107.0;
    constexpr double kFullPathRad = glm::radians(0.7);
    constexpr double kReachM = 18.0 * 1852.0;
    constexpr double kPathReachM = 10.0 * 1852.0;
    constexpr double kLineHalfAngleRad = glm::radians(35.0);
    constexpr double kPathHalfAngleRad = glm::radians(8.0);

    const world::ApproachGuidance guidance(threshold, heading_rad, width_m);
    const world::ApproachPosition place = guidance.position(state.position_ecef_m);
    const simulation::LocalFrame here(simulation::geodetic_from_ecef(state.position_ecef_m));
    const auto towards = [&](double along_m) {
        const simulation::LocalFrame frame(threshold);
        return frame.position_to_ecef(
                   {std::sin(heading_rad) * along_m, 0.0, -std::cos(heading_rad) * along_m}) -
               state.position_ecef_m;
    };
    RunwaySight sight;
    sight.direction_body =
        glm::conjugate(state.ecef_from_body) * glm::normalize(towards(world::ApproachGuidance::kAimPointM));
    const glm::dvec3 way = here.vector_to_local(towards(0.0));
    sight.distance_m = glm::length(way);
    sight.bearing_rad = std::atan2(way.x, -way.z);
    sight.right_of_line_rad = std::atan2(place.right_m, place.to_threshold_m + length_m);
    sight.above_path_rad = place.glide_path_error_rad;
    sight.full_line_rad = std::atan2(kHalfWidthAtThresholdM, length_m);
    sight.full_path_rad = kFullPathRad;
    sight.line_received = place.to_threshold_m > 0.0 && sight.distance_m < kReachM &&
                          std::abs(sight.right_of_line_rad) < kLineHalfAngleRad;
    sight.path_received = sight.line_received && sight.distance_m < kPathReachM &&
                          std::abs(sight.right_of_line_rad) < kPathHalfAngleRad;
    return sight;
}

RunwaySight carrier_sight(const simulation::AircraftState& state, const glm::dvec3& hook_end_body_m,
                          const world::CarrierPose& carrier) {
    // docs/reference/AIRCRAFT_CARRIER.md, "Needles".
    constexpr double kFullLineRad = glm::radians(6.0);
    constexpr double kFullPathRad = glm::radians(1.4);
    constexpr double kReachM = 20.0 * 1852.0;
    constexpr double kLineHalfAngleRad = glm::radians(20.0);

    const world::FieldFrame landing = carrier.landing_area();
    const double middle_m = world::carrier::landing_length_m() / 2.0;
    const glm::dvec3 aim(0.0, 0.0, middle_m - world::carrier::kTouchdownM);
    const glm::dvec3 hook =
        landing.position_to_local(state.position_ecef_m + state.ecef_from_body * hook_end_body_m);
    // The deck of the ship is flat, and over this distance the Earth is not.
    const double to_go_m = hook.z - aim.z;
    const double above_m = hook.y + to_go_m * to_go_m / (2.0 * simulation::kEarthEquatorialRadiusM);

    RunwaySight sight;
    const glm::dvec3 way = landing.position_to_ecef(aim) - state.position_ecef_m;
    sight.direction_body = glm::conjugate(state.ecef_from_body) * glm::normalize(way);
    sight.distance_m = glm::length(way);
    const glm::dvec3 level =
        simulation::LocalFrame(simulation::geodetic_from_ecef(state.position_ecef_m)).vector_to_local(way);
    sight.bearing_rad = std::atan2(level.x, -level.z);
    sight.right_of_line_rad = std::atan2(hook.x, to_go_m);
    sight.above_path_rad = std::atan2(above_m, to_go_m) - glm::radians(world::carrier::kGlideSlopeDeg);
    sight.full_line_rad = kFullLineRad;
    sight.full_path_rad = kFullPathRad;
    sight.line_received =
        to_go_m > 0.0 && sight.distance_m < kReachM && std::abs(sight.right_of_line_rad) < kLineHalfAngleRad;
    sight.path_received = sight.line_received;
    return sight;
}

std::optional<SteerPoint> steering(const CockpitReadings& readings) {
    if (readings.next_point < readings.route.size()) {
        return readings.route[readings.next_point];
    }
    if (const auto& runway = readings.runway) {
        return SteerPoint{"RUNWAY", runway->bearing_rad, runway->distance_m, 0.0};
    }
    return std::nullopt;
}

CockpitReadings cockpit_readings(const simulation::AircraftConfiguration& aircraft,
                                 const simulation::AircraftState& state, const HandPositions& hands,
                                 const aircraft::Loadout& loadout) {
    const Instruments basic = instruments(state);
    const double height_m = basic.altitude_ft * 0.3048;
    const auto air = simulation::standard_atmosphere(height_m);
    const double sea_level_density = simulation::standard_atmosphere(0.0).air_density_kg_m3;
    const double speed = glm::length(state.velocity_ecef_m_s); // There is no wind.

    CockpitReadings r;
    r.airspeed_kt = speed * std::sqrt(air.air_density_kg_m3 / sea_level_density) * kKnotsPerMeterPerSecond;
    r.mach = speed / air.speed_of_sound_m_s;
    r.altitude_ft = basic.altitude_ft;
    r.climb_fpm = basic.climb_fpm;
    r.pitch_rad = basic.pitch_rad;
    r.bank_rad = basic.bank_rad;
    const simulation::LocalFrame frame(simulation::geodetic_from_ecef(state.position_ecef_m));
    const glm::dvec3 nose = frame.vector_to_local(state.ecef_from_body * glm::dvec3(0.0, 0.0, -1.0));
    r.heading_rad = std::atan2(nose.x, -nose.z);
    // The probes need moving air: below about 30 kt they point anywhere.
    constexpr double kProbeSpeedMS = 15.0;
    r.angle_of_attack_deg = speed > kProbeSpeedMS ? glm::degrees(state.angle_of_attack_rad) : 0.0;
    r.load_factor = state.load_factor;
    r.loadout = loadout;
    r.gross_weight_lb = simulation::mass_kg(aircraft, state) * kPoundsPerKilogram;
    r.fuel_lb = state.fuel_kg * kPoundsPerKilogram;
    r.full_fuel_lb = aircraft.fuel_capacity_kg * kPoundsPerKilogram;
    r.gear_extension = state.gear_extension;
    r.speed_brake = state.speed_brake;
    r.hook = state.hook;
    r.on_ground = state.on_ground;
    r.velocity_body_m_s = glm::conjugate(state.ecef_from_body) * state.velocity_ecef_m_s;
    r.hands = hands;

    if (state.fuel_kg > 0.0) {
        r.fuel_flow_pph =
            simulation::engine_output(aircraft, state.throttle, air.air_density_kg_m3, speed).flow_kg_s *
            3600.0 * kPoundsPerKilogram;
        const double dry = std::clamp(state.throttle / kMilitaryPower, 0.0, 1.0);
        const double reheat =
            std::clamp((state.throttle - kMilitaryPower) / (1.0 - kMilitaryPower), 0.0, 1.0);
        r.engine_rpm_percent = 70.0 * state.engine_speed + 25.0 * dry;
        r.turbine_temperature_c = 450.0 * state.engine_speed + 450.0 * dry;
        r.oil_pressure_psi = 25.0 * state.engine_speed + 25.0 * dry;
        // Wide open at idle on the ground, closed at military power, open again in reheat.
        r.nozzle_percent =
            std::max(80.0 * (1.0 - dry) * (state.gear_extension > 0.5 ? 1.0 : 0.1), reheat * 90.0);
    }
    constexpr double kGenerator = 0.85; // Of idle; that of the F-16 takes over at about 60% of full speed.
    r.powered = state.engine_speed > kGenerator || !state.on_ground;
    r.cabin_altitude_ft = cabin_altitude(basic.altitude_ft);
    return r;
}

} // namespace circuit::game

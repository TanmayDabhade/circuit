#include "simulation/catapult.h"

#include "simulation/aerodynamics.h"
#include "simulation/geodesy.h"
#include "simulation/propulsion.h"
#include "simulation/simulation_clock.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace circuit::simulation {
namespace {

// All estimated: docs/reference/AIRCRAFT_CARRIER.md.
constexpr double kShuttleReachM = 1.0;
constexpr double kShuttleSideM = 0.75;
constexpr double kFastestHookUpM_s = 2.0;
constexpr double kMostTurnedDeg = 10.0;
constexpr double kFullThrottle = 0.95;
constexpr double kFreeBrake = 0.1;
constexpr double kReadyS = 2.0;
constexpr double kOverStall = 1.2;

/// Over the deck, at the end of the stroke: enough to fly at this weight, as far as the catapult can give it.
double end_speed_m_s(const AircraftConfiguration& c, const AircraftState& s, const EnvironmentState& air,
                     const Catapult& catapult, const glm::dvec3& way) {
    const double mass = mass_kg(c, s);
    const double most = std::sqrt(2.0 * catapult.energy_j / mass);
    const double stall = std::sqrt(2.0 * mass * kStandardGravityM_s2 /
                                   (air.air_density_kg_m3 * c.aero.area_m2 * lift_curve(c, s).peak));
    const double wind_over_deck = glm::dot(catapult.velocity_ecef_m_s - air.wind_ecef_m_s, way);
    return std::min(kOverStall * stall - wind_over_deck, most);
}

} // namespace

glm::dvec3 pull_by_catapult(const AircraftConfiguration& aircraft, AircraftState& state,
                            const AircraftControls& controls, const EnvironmentState& environment,
                            const SurfaceQuery& surface, const glm::dvec3& acceleration_m_s2) {
    const auto let_go = [&] {
        state.catapult = CatapultPhase::kFree;
        state.catapult_ready_s = 0.0;
        state.catapult_end_m_s = 0.0;
        return acceleration_m_s2;
    };
    if (!aircraft.launch_bar || !aircraft.ground_rig || aircraft.aero.area_m2 <= 0.0) {
        return acceleration_m_s2;
    }
    const GroundRig& rig = *aircraft.ground_rig;
    const glm::dvec3 nose_wheel =
        state.position_ecef_m +
        state.ecef_from_body * (rig.centre_from_origin_body_m + rig.struts[0].arm_body_m);
    const auto catapult = surface.catapult(geodetic_from_ecef(nose_wheel));
    if (!catapult) {
        return let_go();
    }
    const glm::dvec3 up = glm::normalize(catapult->from_ecef_m);
    const auto level = [&](const glm::dvec3& vector) { return vector - up * glm::dot(vector, up); };
    const glm::dvec3 track = level(catapult->to_ecef_m - catapult->from_ecef_m);
    const double stroke_m = glm::length(track);
    const glm::dvec3 way = track / stroke_m;
    const glm::dvec3 right = glm::cross(way, up);
    const glm::dvec3 place = nose_wheel - catapult->from_ecef_m;
    const double along_m = glm::dot(place, way);
    const double aside_m = glm::dot(place, right);
    const glm::dvec3 over_deck = level(state.velocity_ecef_m_s - catapult->velocity_ecef_m_s);

    if (state.catapult == CatapultPhase::kFree) {
        const glm::dvec3 nose = state.ecef_from_body * glm::dvec3(0.0, 0.0, -1.0);
        if (std::abs(along_m) > kShuttleReachM || std::abs(aside_m) > kShuttleSideM ||
            glm::dot(nose, way) < std::cos(glm::radians(kMostTurnedDeg)) ||
            glm::length(over_deck) > kFastestHookUpM_s) {
            return acceleration_m_s2;
        }
        state.catapult = CatapultPhase::kHeld;
    }
    if (state.catapult == CatapultPhase::kHeld) {
        const bool ready = controls.throttle >= kFullThrottle &&
                           std::max(controls.brake_left, controls.brake_right) < kFreeBrake;
        state.catapult_ready_s = ready ? state.catapult_ready_s + kStepSeconds : 0.0;
        if (state.catapult_ready_s < kReadyS) {
            // The holdback takes the thrust, and what is left of the speed within a tenth of a second.
            return acceleration_m_s2 - level(acceleration_m_s2) - over_deck / 0.1;
        }
        state.catapult = CatapultPhase::kStroke;
        state.catapult_end_m_s = end_speed_m_s(aircraft, state, environment, *catapult, way);
    }
    const double left_m = stroke_m - along_m;
    if (left_m <= 0.0) {
        return let_go();
    }
    const double speed_m_s = glm::dot(over_deck, way);
    // Even along the whole stroke. Within the last metre there is nothing left to correct.
    const double pull = (state.catapult_end_m_s * state.catapult_end_m_s - speed_m_s * speed_m_s) /
                        (2.0 * std::max(left_m, 1.0));
    // The shuttle runs in a slot: it leads the nose wheel back to the line.
    const double aside_m_s = glm::dot(over_deck, right);
    return acceleration_m_s2 - level(acceleration_m_s2) + way * pull -
           right * (6.0 * aside_m_s + 9.0 * aside_m);
}

} // namespace circuit::simulation

#include "game/flight_controls.h"

#include "game/axis_response.h"
#include "simulation/simulation_clock.h"

#include <algorithm>
#include <glm/geometric.hpp>

namespace circuit::game {
namespace {

/// Same lever speed as the Rust simulator: 0.6 of full travel per second (docs/engineering/CODEX_HANDOFF.md).
constexpr double kThrottlePerStep = 0.6 / simulation::kStepsPerSecond;

/// The parking brake of the F-16 lets go when the throttle is an inch beyond idle, about a fifth of its way.
constexpr double kParkingBrakeEnds = 0.2;

} // namespace

bool may_stop_engine(const simulation::AircraftState& state) {
    constexpr double kStandingM_s = 15.0; // On the ship, which sails at 13.
    return state.on_ground && glm::length(state.velocity_ecef_m_s) < kStandingM_s;
}

simulation::AircraftControls FlightControls::step(const input::InputState& keys) {
    using input::Axis;
    using input::Key;
    const auto deflection = [&](Key negative, Key positive, Axis axis) {
        return std::clamp(static_cast<double>(keys.axis(negative, positive)) +
                              axis_response(static_cast<double>(keys.axis(axis))),
                          -1.0, 1.0);
    };
    if (keys.pressed(Key::kLeftBracket)) {
        levers_.flap_setting = std::max(levers_.flap_setting - 1, 0);
    }
    if (keys.pressed(Key::kRightBracket)) {
        levers_.flap_setting = std::min(levers_.flap_setting + 1, last_flap_setting_);
    }
    if (keys.pressed(Key::kG)) {
        toggle_gear();
    }
    if (keys.pressed(Key::kJ)) {
        toggle_hook();
    }
    if (keys.pressed(Key::kK)) {
        levers_.speed_brake = !levers_.speed_brake;
    }
    const double throttle_direction =
        std::clamp(static_cast<double>(keys.axis(Key::kMinus, Key::kEquals)) +
                       axis_response(static_cast<double>(keys.axis(Axis::kRightTrigger))) -
                       axis_response(static_cast<double>(keys.axis(Axis::kLeftTrigger))),
                   -1.0, 1.0);
    if (keys.axis_moved(Axis::kLever)) { // Only then, so a resting lever does not hold the throttle.
        levers_.throttle = static_cast<double>(keys.axis(Axis::kLever));
    }
    levers_.throttle = std::clamp(levers_.throttle + throttle_direction * kThrottlePerStep, 0.0, 1.0);

    simulation::AircraftControls controls = levers_;
    controls.pitch = deflection(Key::kUp, Key::kDown, Axis::kLeftY);
    controls.roll = deflection(Key::kLeft, Key::kRight, Axis::kLeftX);
    controls.yaw = deflection(Key::kZ, Key::kX, Axis::kRightX);
    parking_brake_ = parking_brake_ && levers_.throttle < kParkingBrakeEnds;
    const bool both_brakes = keys.down(Key::kB) || parking_brake_;
    controls.brake_left = both_brakes || keys.down(Key::kComma) ? 1.0 : 0.0;
    controls.brake_right = both_brakes || keys.down(Key::kPeriod) ? 1.0 : 0.0;
    return controls;
}

} // namespace circuit::game

#pragma once

#include <algorithm>
#include <cmath>

namespace circuit::simulation {

/// The pilot's commands for one simulation step. These are lever and stick positions, not rates, so a step's
/// outcome never depends on how often input was sampled.
struct AircraftControls {
    double pitch = 0.0;       ///< [-1, 1], +1 is full back stick (nose up).
    double roll = 0.0;        ///< [-1, 1], +1 is full right stick (right wing down).
    double yaw = 0.0;         ///< [-1, 1], +1 is full right pedal (nose right).
    double throttle = 0.0;    ///< [0, 1], the lever position; engine response is the simulation's business.
    double brake_left = 0.0;  ///< [0, 1]
    double brake_right = 0.0; ///< [0, 1]
    int flap_setting = 0;     ///< Index into the aircraft's flap settings; clamped by the simulation.
    bool gear_down = true;    ///< Handle position; ignored by fixed-gear aircraft.
    bool speed_brake = false; ///< Switch out; ignored by aircraft without one.
    bool hook_down = false;   ///< Switch down; ignored by aircraft without one.
    bool engine_on = true;    ///< Starts the engine, or cuts its fuel.
};

/// Brings every axis into its documented range and turns non-finite values into neutral. The simulation
/// applies this to all input, so no sensitivity setting or faulty device can command more than full
/// deflection.
inline AircraftControls sanitized(AircraftControls controls) {
    const auto bounded = [](double value, double low) {
        return std::isfinite(value) ? std::clamp(value, low, 1.0) : 0.0;
    };
    controls.pitch = bounded(controls.pitch, -1.0);
    controls.roll = bounded(controls.roll, -1.0);
    controls.yaw = bounded(controls.yaw, -1.0);
    controls.throttle = bounded(controls.throttle, 0.0);
    controls.brake_left = bounded(controls.brake_left, 0.0);
    controls.brake_right = bounded(controls.brake_right, 0.0);
    controls.flap_setting = std::max(controls.flap_setting, 0);
    return controls;
}

} // namespace circuit::simulation

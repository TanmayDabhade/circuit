#pragma once

#include "engine/input/input_state.h"
#include "simulation/aircraft_controls.h"
#include "simulation/aircraft_state.h"

namespace circuit::game {

/// Whether a click may cut the fuel: not in the air or while rolling, where it can only be a mistake.
bool may_stop_engine(const simulation::AircraftState& state);

/// Keyboard, gamepad and joystick as a cockpit. Stick, pedals and brakes spring back when their keys are
/// released; throttle, flap and gear levers stay where they were left, also when the window loses focus.
///
/// Stick keys give full deflection; the simulation moves the surfaces at their own rate.
class FlightControls {
public:
    /// `flap_settings` is how many settings the aircraft has, at least 1. `levers` gives the first positions
    /// of throttle, flaps, gear, engine and, as brakes that are on, the parking brake.
    explicit FlightControls(int flap_settings, const simulation::AircraftControls& levers = {})
        : last_flap_setting_(flap_settings - 1), parking_brake_(levers.brake_left > 0.0), levers_(levers) {}

    /// The same as a press of its key, for a click on the handle.
    void toggle_gear() { levers_.gear_down = !levers_.gear_down; }
    void toggle_hook() { levers_.hook_down = !levers_.hook_down; }
    /// These have only switches in the cockpit.
    void toggle_engine() { levers_.engine_on = !levers_.engine_on; }
    void toggle_parking_brake() { parking_brake_ = !parking_brake_; }
    /// The next setting, and after the last the first.
    void next_flaps() { levers_.flap_setting = (levers_.flap_setting + 1) % (last_flap_setting_ + 1); }

    /// Holds both wheels until the throttle goes forward.
    bool parking_brake() const { return parking_brake_; }

    /// Moves the levers by one simulation step and returns the commands for that step. `keys` are the keys of
    /// that step, from StepInput.
    simulation::AircraftControls step(const input::InputState& keys);

private:
    int last_flap_setting_;
    bool parking_brake_;
    simulation::AircraftControls levers_; ///< Only the fields of what stays where it is left.
};

} // namespace circuit::game

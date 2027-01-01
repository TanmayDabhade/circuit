#pragma once

#include "engine/input/input_state.h"
#include "simulation/aircraft_controls.h"

namespace circuit::game {

/// Keyboard, gamepad and joystick as a cockpit. Stick, pedals and brakes spring back when their keys are
/// released; throttle, flap and gear levers stay where they were left, also when the window loses focus.
///
/// Stick keys give full deflection; the simulation moves the surfaces at their own rate.
class FlightControls {
public:
    /// `flap_settings` is how many settings the aircraft has, at least 1. `levers` gives the first positions
    /// of throttle, flaps and gear: by default idle, up and down.
    explicit FlightControls(int flap_settings, const simulation::AircraftControls& levers = {})
        : last_flap_setting_(flap_settings - 1), levers_(levers) {}

    /// The same as a press of its key, for a click on the handle.
    void toggle_gear() { levers_.gear_down = !levers_.gear_down; }
    void toggle_hook() { levers_.hook_down = !levers_.hook_down; }

    /// Moves the levers by one simulation step and returns the commands for that step. `keys` are the keys of
    /// that step, from StepInput.
    simulation::AircraftControls step(const input::InputState& keys);

private:
    int last_flap_setting_;
    simulation::AircraftControls levers_; ///< Only the fields of what stays where it is left.
};

} // namespace circuit::game

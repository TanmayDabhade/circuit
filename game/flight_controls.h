#pragma once

#include "engine/input/input_state.h"
#include "simulation/aircraft_controls.h"

namespace circuit::game {

/// The keyboard as a cockpit. Stick, pedals and brakes spring back when their keys are released; throttle,
/// flap and gear levers stay where they were left, also when the window loses focus.
///
/// Stick keys give full deflection; the simulation moves the surfaces at their own rate.
class FlightControls {
public:
    /// `flap_settings` is how many settings the aircraft has, at least 1. The levers start at idle, flaps up
    /// and gear down.
    explicit FlightControls(int flap_settings) : last_flap_setting_(flap_settings - 1) {}

    /// Moves the levers that react to a key going down. Call once per frame, even if the frame has no step,
    /// or short presses are lost.
    void handle_presses(const input::InputState& input);

    /// Moves the throttle by one simulation step and returns the commands for that step.
    simulation::AircraftControls step(const input::InputState& input);

private:
    int last_flap_setting_;
    simulation::AircraftControls levers_; ///< Only the throttle, flap and gear fields are used.
};

} // namespace circuit::game

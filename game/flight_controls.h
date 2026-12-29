#pragma once

#include "engine/input/input_state.h"
#include "simulation/aircraft_controls.h"

namespace circuit::game {

/// Keyboard flight controls: arrows for the stick (down arrow pulls back), Z and X for the pedals.
/// Keys give full deflection; the simulation moves the surfaces at their own rate, once per step, so the
/// result does not depend on the display frame rate.
inline simulation::AircraftControls flight_controls(const input::InputState& input) {
    using input::Key;
    simulation::AircraftControls controls;
    controls.pitch = static_cast<double>(input.axis(Key::kUp, Key::kDown));
    controls.roll = static_cast<double>(input.axis(Key::kLeft, Key::kRight));
    controls.yaw = static_cast<double>(input.axis(Key::kZ, Key::kX));
    return controls;
}

} // namespace circuit::game

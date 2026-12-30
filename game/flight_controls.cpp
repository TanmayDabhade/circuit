#include "game/flight_controls.h"

#include "simulation/simulation_clock.h"

#include <algorithm>

namespace circuit::game {
namespace {

/// Same lever speed as the Rust simulator: 0.6 of full travel per second (docs/engineering/CODEX_HANDOFF.md).
constexpr double kThrottlePerStep = 0.6 / simulation::kStepsPerSecond;

} // namespace

void FlightControls::handle_presses(const input::InputState& input) {
    using input::Key;
    if (input.pressed(Key::kLeftBracket)) {
        levers_.flap_setting = std::max(levers_.flap_setting - 1, 0);
    }
    if (input.pressed(Key::kRightBracket)) {
        levers_.flap_setting = std::min(levers_.flap_setting + 1, last_flap_setting_);
    }
    if (input.pressed(Key::kG)) {
        levers_.gear_down = !levers_.gear_down;
    }
}

simulation::AircraftControls FlightControls::step(const input::InputState& input) {
    using input::Key;
    const double throttle_direction = static_cast<double>(input.axis(Key::kMinus, Key::kEquals));
    levers_.throttle = std::clamp(levers_.throttle + throttle_direction * kThrottlePerStep, 0.0, 1.0);

    simulation::AircraftControls controls = levers_;
    controls.pitch = static_cast<double>(input.axis(Key::kUp, Key::kDown));
    controls.roll = static_cast<double>(input.axis(Key::kLeft, Key::kRight));
    controls.yaw = static_cast<double>(input.axis(Key::kZ, Key::kX));
    const bool both_brakes = input.down(Key::kB);
    controls.brake_left = both_brakes || input.down(Key::kComma) ? 1.0 : 0.0;
    controls.brake_right = both_brakes || input.down(Key::kPeriod) ? 1.0 : 0.0;
    return controls;
}

} // namespace circuit::game

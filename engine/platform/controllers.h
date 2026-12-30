#pragma once

#include "engine/input/input_state.h"

#include <SDL3/SDL.h>
#include <memory>
#include <vector>

namespace circuit::platform {

/// Gamepads and joysticks. Turns their SDL events into axes and keys, so the game does not see devices.
///
/// Gamepad: sticks and triggers are the axes of their names; Y is the G key, A is B, and the cross up and
/// down are [ and ]. Joystick: axes 0 and 1 are the left stick, 2 (twist) is the right stick's X, 3 is the
/// lever; buttons 1 to 4 are B, G, [ and ]. Of several devices the one that moved last counts.
class Controllers {
public:
    /// Returns true if the event was about a gamepad or joystick.
    bool handle(const SDL_Event& event, input::InputState& input);

private:
    struct GamepadCloser {
        void operator()(SDL_Gamepad* gamepad) const { SDL_CloseGamepad(gamepad); }
    };
    struct JoystickCloser {
        void operator()(SDL_Joystick* joystick) const { SDL_CloseJoystick(joystick); }
    };

    void add_gamepad(SDL_JoystickID id);
    void add_joystick(SDL_JoystickID id);
    bool has_joystick(SDL_JoystickID id) const;

    std::vector<std::unique_ptr<SDL_Gamepad, GamepadCloser>> gamepads_;
    std::vector<std::unique_ptr<SDL_Joystick, JoystickCloser>> joysticks_; ///< Those that are not gamepads.
};

} // namespace circuit::platform

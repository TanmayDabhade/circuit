#include "engine/platform/controllers.h"

#include "engine/core/log.h"

#include <algorithm>
#include <chrono>
#include <optional>

namespace circuit::platform {
namespace {

using input::Axis;
using input::Key;

/// SDL's range is -32768 to 32767.
float normalized(Sint16 value) {
    return std::max(static_cast<float>(value) / 32767.0F, -1.0F);
}

std::optional<Axis> axis_of(SDL_GamepadAxis axis) {
    switch (axis) {
    case SDL_GAMEPAD_AXIS_LEFTX:
        return Axis::kLeftX;
    case SDL_GAMEPAD_AXIS_LEFTY:
        return Axis::kLeftY;
    case SDL_GAMEPAD_AXIS_RIGHTX:
        return Axis::kRightX;
    case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:
        return Axis::kLeftTrigger;
    case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER:
        return Axis::kRightTrigger;
    default:
        return std::nullopt;
    }
}

std::optional<Key> key_of(SDL_GamepadButton button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
        return Key::kU;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
        return Key::kI;
    case SDL_GAMEPAD_BUTTON_BACK:
        return Key::kSpace;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK:
        return Key::kH;
    case SDL_GAMEPAD_BUTTON_WEST:
        return Key::k8;
    case SDL_GAMEPAD_BUTTON_EAST:
        return Key::k9;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
        return Key::k0;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
        return Key::kComma;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
        return Key::kPeriod;
    case SDL_GAMEPAD_BUTTON_SOUTH:
        return Key::kB;
    case SDL_GAMEPAD_BUTTON_NORTH:
        return Key::kG;
    case SDL_GAMEPAD_BUTTON_DPAD_UP:
        return Key::kLeftBracket;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
        return Key::kRightBracket;
    default:
        return std::nullopt;
    }
}

std::optional<Key> key_of_joystick_button(Uint8 button) {
    switch (button) {
    case 0:
        return Key::kB;
    case 1:
        return Key::kG;
    case 2:
        return Key::kLeftBracket;
    case 4:
        return Key::kU;
    case 5:
        return Key::kI;
    case 6:
        return Key::kSpace;
    case 3:
        return Key::kRightBracket;
    default:
        return std::nullopt;
    }
}

} // namespace

void Controllers::add_gamepad(SDL_JoystickID id) {
    std::unique_ptr<SDL_Gamepad, GamepadCloser> gamepad(SDL_OpenGamepad(id));
    if (!gamepad) {
        core::log_warning("Could not use a gamepad: {}", SDL_GetError());
        return;
    }
    const char* name = SDL_GetGamepadName(gamepad.get());
    core::log_info("Gamepad: {}", name != nullptr ? name : "unnamed");
    gamepads_.push_back(std::move(gamepad));
}

void Controllers::add_joystick(SDL_JoystickID id) {
    std::unique_ptr<SDL_Joystick, JoystickCloser> joystick(SDL_OpenJoystick(id));
    if (!joystick) {
        core::log_warning("Could not use a joystick: {}", SDL_GetError());
        return;
    }
    const char* name = SDL_GetJoystickName(joystick.get());
    core::log_info("Joystick: {}", name != nullptr ? name : "unnamed");
    joysticks_.push_back(std::move(joystick));
}

bool Controllers::has_joystick(SDL_JoystickID id) const {
    return std::ranges::any_of(
        joysticks_, [id](const auto& joystick) { return SDL_GetJoystickID(joystick.get()) == id; });
}

bool Controllers::handle(const SDL_Event& event, input::InputState& input) {
    const std::chrono::nanoseconds time(event.common.timestamp);
    switch (event.type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        add_gamepad(event.gdevice.which);
        return true;
    case SDL_EVENT_GAMEPAD_REMOVED:
        std::erase_if(gamepads_,
                      [&](const auto& g) { return SDL_GetGamepadID(g.get()) == event.gdevice.which; });
        input.center_axes(time);
        return true;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (const auto axis = axis_of(static_cast<SDL_GamepadAxis>(event.gaxis.axis))) {
            input.set_axis(*axis, normalized(event.gaxis.value), time);
        }
        return true;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (const auto key = key_of(static_cast<SDL_GamepadButton>(event.gbutton.button))) {
            input.set_key(*key, event.gbutton.down, time);
        }
        return true;
    case SDL_EVENT_JOYSTICK_ADDED:
        // A gamepad is announced as a joystick too.
        if (!SDL_IsGamepad(event.jdevice.which)) {
            add_joystick(event.jdevice.which);
        }
        return true;
    case SDL_EVENT_JOYSTICK_REMOVED:
        if (has_joystick(event.jdevice.which)) {
            std::erase_if(joysticks_,
                          [&](const auto& j) { return SDL_GetJoystickID(j.get()) == event.jdevice.which; });
            input.center_axes(time);
        }
        return true;
    case SDL_EVENT_JOYSTICK_AXIS_MOTION:
        // SDL recentres a device as it goes, which would move the lever; the removal itself centres the rest.
        if (has_joystick(event.jaxis.which) &&
            SDL_JoystickConnected(SDL_GetJoystickFromID(event.jaxis.which))) {
            const float value = normalized(event.jaxis.value);
            if (event.jaxis.axis == 0) {
                input.set_axis(Axis::kLeftX, value, time);
            } else if (event.jaxis.axis == 1) {
                input.set_axis(Axis::kLeftY, value, time);
            } else if (event.jaxis.axis == 2) {
                input.set_axis(Axis::kRightX, value, time);
            } else if (event.jaxis.axis == 3) {
                input.set_axis(Axis::kLever, (1.0F - value) / 2.0F, time); // Forward is negative.
            }
        }
        return true;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
    case SDL_EVENT_JOYSTICK_BUTTON_UP:
        if (const auto key = key_of_joystick_button(event.jbutton.button);
            key && has_joystick(event.jbutton.which)) {
            input.set_key(*key, event.jbutton.down, time);
        }
        return true;
    default:
        return false;
    }
}

} // namespace circuit::platform

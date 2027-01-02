#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace circuit::input {

/// Anything that can be pressed, by its place on the device. Which one does what is up to the game.
struct Button {
    enum class Device : std::uint8_t { kKeyboard, kMouse, kGamepad, kJoystick };
    Device device = Device::kKeyboard;
    /// Keyboard: the usage number of the USB standard (HID Usage Tables, page 7), which belongs to a place on
    /// the keyboard and not to a letter. Mouse: 2 is the middle one, 4 and 5 are at the side.
    /// Gamepad: GamepadButton. Joystick: from 0, and kFirstHat + 4 * hat + direction for its hats.
    std::uint16_t code = 0;

    bool operator==(const Button&) const = default;
};

/// By their places on an Xbox gamepad. Others have other letters there.
enum class GamepadButton : std::uint16_t {
    kA,
    kB,
    kX,
    kY,
    kBack,
    kGuide,
    kStart,
    kLeftStick,
    kRightStick,
    kLeftShoulder,
    kRightShoulder,
    kUp,
    kDown,
    kLeft,
    kRight,
    kShare,
    kRightPaddle1,
    kLeftPaddle1,
    kRightPaddle2,
    kLeftPaddle2,
    kTouchpad,
};

enum class HatDirection : std::uint16_t { kUp, kRight, kDown, kLeft };
inline constexpr std::uint16_t kFirstHat = 1000;
constexpr Button hat_button(int hat, HatDirection direction) {
    return {Button::Device::kJoystick,
            static_cast<std::uint16_t>(kFirstHat + 4 * hat + static_cast<int>(direction))};
}
constexpr Button gamepad_button(GamepadButton button) {
    return {Button::Device::kGamepad, static_cast<std::uint16_t>(button)};
}

/// "G", "Page up", "D-pad left", "Button 3", "Hat up": for the screen and for files. Keys have the name of a
/// US keyboard.
std::string name_of(Button button);
/// The opposite, or nothing for a name that the device does not have.
std::optional<Button> button_from_name(Button::Device device, std::string_view name);

} // namespace circuit::input

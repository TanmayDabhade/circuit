#pragma once

#include "engine/input/button.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <glm/vec2.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::input {

/// The keys Circuit uses, by physical position on a US layout so WASD stays a cluster on every keyboard.
enum class Key {
    kW,
    kA,
    kS,
    kD,
    kQ,
    kE,
    kR,
    kT,
    kZ,
    kX,
    kUp,
    kDown,
    kLeft,
    kRight,
    k1,
    k2,
    k3,
    k4,
    k5,
    k6,
    k7,
    k8,
    k9,
    k0,
    kF,
    kG,
    kB,
    kC,
    kL,
    kMinus,
    kEquals,
    kLeftBracket,
    kRightBracket,
    kComma,
    kPeriod,
    kH,
    kU,
    kI,
    kM,
    kN,
    kO,
    kJ,
    kK,
    kV,
    kY,
    kTab,
    kF3,
    kF5,
    kF6,
    kF7,
    kF8,
    kF12,
    kShift,
    kEnter,
    kSpace,
    kBackspace,
    kEscape,
    kMapPage, ///< No key of its own: only the game's control map sends it.
    kCount
};

/// One key going down or up. The time is on the clock of platform::input_time().
struct KeyChange {
    std::chrono::nanoseconds time{0};
    Key key = Key::kCount;
    bool down = false;
};

/// The same for a button of any device.
struct ButtonChange {
    std::chrono::nanoseconds time{0};
    Button button;
    bool down = false;
};

/// Analogue inputs. Sticks are -1 to 1 with +X right and +Y towards the player, triggers and the lever 0
/// to 1.
enum class Axis { kLeftX, kLeftY, kRightX, kLeftTrigger, kRightTrigger, kLever, kCount };

/// One axis reaching a new position, on the same clock.
struct AxisChange {
    std::chrono::nanoseconds time{0};
    Axis axis = Axis::kCount;
    float value = 0.0F;
};

/// Keyboard, mouse and game controllers for one frame. begin_frame() clears what is per-frame; the window
/// then reports events.
class InputState {
public:
    void begin_frame();
    void set_key(Key key, bool down, std::chrono::nanoseconds time = {});
    /// Every key and button, also those that are no Key.
    void set_button(Button button, bool down, std::chrono::nanoseconds time = {});
    /// Lets go of all buttons of a device that went away.
    void release_device(Button::Device device, std::chrono::nanoseconds time = {});
    void set_orbit_button(bool down) {
        clicked_ = clicked_ || (down && !orbit_button_);
        orbit_button_ = down;
    }
    /// Text that was typed or pasted, as the keyboard layout has it. A backspace is the character '\b'.
    void add_text(std::string_view text) { typed_ += text; }
    void set_pointer(glm::vec2 position_px) { pointer_px_ = position_px; }
    void add_mouse_motion(glm::vec2 points) { mouse_motion_ += points; }
    void add_wheel(float steps) { wheel_ += steps; }
    void set_axis(Axis axis, float value, std::chrono::nanoseconds time = {});
    /// Brings sticks and triggers to rest, for a device that went away. The lever has no resting place and
    /// stays.
    void center_axes(std::chrono::nanoseconds time = {});
    /// Releases everything and centres the axes. Called when the window loses focus, because key-up events
    /// then go elsewhere.
    void release_all(std::chrono::nanoseconds time = {});

    bool down(Key key) const { return down_[index(key)]; }
    /// True only in the frame the key went down.
    bool pressed(Key key) const { return pressed_[index(key)]; }
    /// The same without buttons, motion and wheel of the mouse, for when something over the picture uses
    /// them.
    InputState without_mouse() const;
    /// The same without keys and text, for when they write something. Sticks, levers and the mouse stay.
    InputState without_keys() const;

    /// The same with the keys of another one.
    InputState with_keys_of(const InputState& keys) const;

    const std::string& typed() const { return typed_; }
    /// What happened to the keys in this frame, in order. Key repeat is left out.
    std::span<const KeyChange> key_changes() const { return key_changes_; }
    /// The same for all buttons. What a Button does is not in it: see game/control_map.h.
    std::span<const ButtonChange> button_changes() const { return button_changes_; }
    /// -1, 0 or 1 from a pair of keys.
    float axis(Key negative, Key positive) const {
        return (down(positive) ? 1.0F : 0.0F) - (down(negative) ? 1.0F : 0.0F);
    }
    float axis(Axis axis) const { return axes_[index(axis)]; }
    /// True only in the frame the axis changed.
    bool axis_moved(Axis axis) const { return axis_moved_[index(axis)]; }
    std::span<const AxisChange> axis_changes() const { return axis_changes_; }
    bool orbit_button() const { return orbit_button_; }
    /// True only in the frame the left mouse button went down.
    bool clicked() const { return clicked_; }
    /// Where the mouse is, in pixels from the top left of the window. Negative before it has moved.
    glm::vec2 pointer_px() const { return pointer_px_; }
    glm::vec2 mouse_motion() const { return mouse_motion_; }
    float wheel() const { return wheel_; }

private:
    static std::size_t index(Key key) { return static_cast<std::size_t>(key); }
    static std::size_t index(Axis axis) { return static_cast<std::size_t>(axis); }

    std::array<bool, static_cast<std::size_t>(Key::kCount)> down_{};
    std::array<bool, static_cast<std::size_t>(Key::kCount)> pressed_{};
    std::vector<KeyChange> key_changes_;
    std::vector<Button> buttons_down_;
    std::vector<ButtonChange> button_changes_;
    std::string typed_;
    std::array<float, static_cast<std::size_t>(Axis::kCount)> axes_{};
    std::array<bool, static_cast<std::size_t>(Axis::kCount)> axis_moved_{};
    std::vector<AxisChange> axis_changes_;
    bool orbit_button_ = false;
    bool clicked_ = false;
    glm::vec2 pointer_px_{-1.0F};
    glm::vec2 mouse_motion_{0.0F};
    float wheel_ = 0.0F;
};

} // namespace circuit::input

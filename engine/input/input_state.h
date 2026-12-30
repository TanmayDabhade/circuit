#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <glm/vec2.hpp>
#include <span>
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
    kMinus,
    kEquals,
    kLeftBracket,
    kRightBracket,
    kComma,
    kPeriod,
    kF3,
    kF12,
    kShift,
    kEscape,
    kCount
};

/// One key going down or up. The time is on the clock of platform::input_time().
struct KeyChange {
    std::chrono::nanoseconds time{0};
    Key key = Key::kCount;
    bool down = false;
};

/// Keyboard and mouse for one frame. begin_frame() clears what is per-frame; the window then reports events.
class InputState {
public:
    void begin_frame();
    void set_key(Key key, bool down, std::chrono::nanoseconds time = {});
    void set_orbit_button(bool down) { orbit_button_ = down; }
    void add_mouse_motion(glm::vec2 points) { mouse_motion_ += points; }
    void add_wheel(float steps) { wheel_ += steps; }
    /// Releases everything. Called when the window loses focus, because key-up events then go elsewhere.
    void release_all(std::chrono::nanoseconds time = {});

    bool down(Key key) const { return down_[index(key)]; }
    /// True only in the frame the key went down.
    bool pressed(Key key) const { return pressed_[index(key)]; }
    /// What happened to the keys in this frame, in order. Key repeat is left out.
    std::span<const KeyChange> key_changes() const { return key_changes_; }
    /// -1, 0 or 1 from a pair of keys.
    float axis(Key negative, Key positive) const {
        return (down(positive) ? 1.0F : 0.0F) - (down(negative) ? 1.0F : 0.0F);
    }
    bool orbit_button() const { return orbit_button_; }
    glm::vec2 mouse_motion() const { return mouse_motion_; }
    float wheel() const { return wheel_; }

private:
    static std::size_t index(Key key) { return static_cast<std::size_t>(key); }

    std::array<bool, static_cast<std::size_t>(Key::kCount)> down_{};
    std::array<bool, static_cast<std::size_t>(Key::kCount)> pressed_{};
    std::vector<KeyChange> key_changes_;
    bool orbit_button_ = false;
    glm::vec2 mouse_motion_{0.0F};
    float wheel_ = 0.0F;
};

} // namespace circuit::input

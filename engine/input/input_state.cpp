#include "engine/input/input_state.h"

namespace circuit::input {

void InputState::begin_frame() {
    pressed_.fill(false);
    key_changes_.clear();
    typed_.clear();
    axis_moved_.fill(false);
    axis_changes_.clear();
    mouse_motion_ = glm::vec2(0.0F);
    wheel_ = 0.0F;
    clicked_ = false;
}

InputState InputState::without_mouse() const {
    InputState result = *this;
    result.orbit_button_ = result.clicked_ = false;
    result.mouse_motion_ = {};
    result.wheel_ = 0.0F;
    return result;
}

InputState InputState::without_keys() const {
    InputState result = *this;
    result.down_.fill(false);
    result.pressed_.fill(false);
    result.key_changes_.clear();
    result.typed_.clear();
    return result;
}

void InputState::set_key(Key key, bool down, std::chrono::nanoseconds time) {
    if (down == down_[index(key)]) {
        return;
    }
    if (down) {
        pressed_[index(key)] = true;
    }
    down_[index(key)] = down;
    key_changes_.push_back({time, key, down});
}

void InputState::release_all(std::chrono::nanoseconds time) {
    for (std::size_t i = 0; i < down_.size(); ++i) {
        set_key(static_cast<Key>(i), false, time);
    }
    center_axes(time);
    orbit_button_ = false;
}

void InputState::set_axis(Axis axis, float value, std::chrono::nanoseconds time) {
    if (value == axes_[index(axis)]) {
        return;
    }
    axes_[index(axis)] = value;
    axis_moved_[index(axis)] = true;
    axis_changes_.push_back({time, axis, value});
}

void InputState::center_axes(std::chrono::nanoseconds time) {
    for (const Axis axis :
         {Axis::kLeftX, Axis::kLeftY, Axis::kRightX, Axis::kLeftTrigger, Axis::kRightTrigger}) {
        set_axis(axis, 0.0F, time);
    }
}

} // namespace circuit::input

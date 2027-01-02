#include "engine/input/input_state.h"

#include <algorithm>

namespace circuit::input {

void InputState::begin_frame() {
    pressed_.fill(false);
    key_changes_.clear();
    button_changes_.clear();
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
    result.button_changes_.clear();
    result.typed_.clear();
    return result;
}

InputState InputState::with_keys_of(const InputState& keys) const {
    InputState result = *this;
    result.down_ = keys.down_;
    result.pressed_ = keys.pressed_;
    result.key_changes_ = keys.key_changes_;
    return result;
}

void InputState::set_button(Button button, bool down, std::chrono::nanoseconds time) {
    const auto found = std::ranges::find(buttons_down_, button);
    if (down == (found != buttons_down_.end())) {
        return;
    }
    if (down) {
        buttons_down_.push_back(button);
    } else {
        buttons_down_.erase(found);
    }
    button_changes_.push_back({time, button, down});
}

void InputState::release_device(Button::Device device, std::chrono::nanoseconds time) {
    const std::vector<Button> held = buttons_down_; // Which changes meanwhile.
    for (const Button& button : held) {
        if (button.device == device) {
            set_button(button, false, time);
        }
    }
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
    for (const auto device : {Button::Device::kKeyboard, Button::Device::kMouse, Button::Device::kGamepad,
                              Button::Device::kJoystick}) {
        release_device(device, time);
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

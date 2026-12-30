#include "engine/input/input_state.h"

namespace circuit::input {

void InputState::begin_frame() {
    pressed_.fill(false);
    key_changes_.clear();
    mouse_motion_ = glm::vec2(0.0F);
    wheel_ = 0.0F;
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
    orbit_button_ = false;
}

} // namespace circuit::input

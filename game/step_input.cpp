#include "game/step_input.h"

namespace circuit::game {

void StepInput::queue(const input::InputState& frame) {
    waiting_keys_.insert(waiting_keys_.end(), frame.key_changes().begin(), frame.key_changes().end());
    waiting_axes_.insert(waiting_axes_.end(), frame.axis_changes().begin(), frame.axis_changes().end());
}

void StepInput::resume(const input::InputState& now) {
    waiting_keys_.clear();
    waiting_axes_.clear();
    // As changes, so that a lever that moved in the meantime counts as moved.
    for (int key = 0; key < static_cast<int>(input::Key::kCount); ++key) {
        waiting_keys_.push_back({std::chrono::nanoseconds(0), static_cast<input::Key>(key), false});
    }
    for (int i = 0; i < static_cast<int>(input::Axis::kCount); ++i) {
        const auto axis = static_cast<input::Axis>(i);
        waiting_axes_.push_back({std::chrono::nanoseconds(0), axis, now.axis(axis)});
    }
}

const input::InputState& StepInput::advance_to(std::chrono::nanoseconds step_end) {
    state_.begin_frame();
    while (!waiting_keys_.empty() && waiting_keys_.front().time < step_end) {
        const input::KeyChange& change = waiting_keys_.front();
        state_.set_key(change.key, change.down, change.time);
        waiting_keys_.pop_front();
    }
    while (!waiting_axes_.empty() && waiting_axes_.front().time < step_end) {
        const input::AxisChange& change = waiting_axes_.front();
        state_.set_axis(change.axis, change.value, change.time);
        waiting_axes_.pop_front();
    }
    return state_;
}

} // namespace circuit::game

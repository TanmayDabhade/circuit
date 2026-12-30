#include "game/step_input.h"

namespace circuit::game {

void StepInput::queue(const input::InputState& frame) {
    waiting_keys_.insert(waiting_keys_.end(), frame.key_changes().begin(), frame.key_changes().end());
    waiting_axes_.insert(waiting_axes_.end(), frame.axis_changes().begin(), frame.axis_changes().end());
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

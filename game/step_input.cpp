#include "game/step_input.h"

namespace circuit::game {

void StepInput::queue(const input::InputState& frame) {
    waiting_.insert(waiting_.end(), frame.key_changes().begin(), frame.key_changes().end());
}

const input::InputState& StepInput::advance_to(std::chrono::nanoseconds step_end) {
    keys_.begin_frame();
    while (!waiting_.empty() && waiting_.front().time < step_end) {
        const input::KeyChange& change = waiting_.front();
        keys_.set_key(change.key, change.down, change.time);
        waiting_.pop_front();
    }
    return keys_;
}

} // namespace circuit::game

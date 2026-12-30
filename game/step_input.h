#pragma once

#include "engine/input/input_state.h"

#include <chrono>
#include <deque>

namespace circuit::game {

/// Hands key and axis changes to the simulation step during which they happened, instead of to the next drawn
/// frame, so the same key times give the same commands at any frame rate (N01 in
/// docs/reference/KNOWN_DEFECTS.md).
class StepInput {
public:
    /// Adds the changes of one frame.
    void queue(const input::InputState& frame);

    /// After a pause: forgets what waits, lets go of all keys and takes the axes as they are now.
    void resume(const input::InputState& now);

    /// Keys and axes as a step ending at `step_end` sees them: every change before that moment counts, and
    /// pressed() is true for keys that went down since the previous call. Valid until the next call.
    const input::InputState& advance_to(std::chrono::nanoseconds step_end);

private:
    std::deque<input::KeyChange> waiting_keys_;
    std::deque<input::AxisChange> waiting_axes_;
    input::InputState state_;
};

} // namespace circuit::game

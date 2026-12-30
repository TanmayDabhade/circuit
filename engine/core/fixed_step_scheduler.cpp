#include "engine/core/fixed_step_scheduler.h"

#include <algorithm>
#include <stdexcept>

namespace circuit::core {
namespace {

constexpr std::int64_t kNanosecondsPerSecond = 1'000'000'000;
/// Longer gaps are suspensions, not frames. Clamping also keeps the multiplication far from overflow.
constexpr std::chrono::nanoseconds kLongestFrame = std::chrono::hours(1);

} // namespace

FixedStepScheduler::FixedStepScheduler(int steps_per_second, int max_steps_per_frame)
    : steps_per_second_(steps_per_second), max_steps_(max_steps_per_frame) {
    if (steps_per_second <= 0 || max_steps_per_frame <= 0) {
        throw std::invalid_argument("FixedStepScheduler needs a positive rate and step limit");
    }
}

FixedStepScheduler::Frame FixedStepScheduler::advance(std::chrono::nanoseconds elapsed) {
    elapsed = std::clamp(elapsed, std::chrono::nanoseconds(0), kLongestFrame);
    accumulated_ += elapsed.count() * steps_per_second_;

    Frame frame;
    const std::int64_t due = accumulated_ / kNanosecondsPerSecond;
    const std::int64_t run = std::min(due, max_steps_);
    accumulated_ -= due * kNanosecondsPerSecond;
    frame.steps = static_cast<int>(run);
    frame.dropped = std::chrono::nanoseconds((due - run) * kNanosecondsPerSecond / steps_per_second_);
    frame.interpolation = static_cast<double>(accumulated_) / static_cast<double>(kNanosecondsPerSecond);
    return frame;
}

std::chrono::nanoseconds FixedStepScheduler::step_age(const Frame& frame, int step) const {
    const std::int64_t scaled = accumulated_ + (frame.steps - 1 - step) * kNanosecondsPerSecond;
    return std::chrono::nanoseconds((scaled + steps_per_second_ - 1) / steps_per_second_);
}

} // namespace circuit::core

#pragma once

#include <chrono>
#include <cstdint>

namespace circuit::core {

/// Turns irregular frame times into a whole number of fixed simulation steps.
///
/// Time is accumulated as integer nanoseconds multiplied by the step rate, so 1/60 s is exact and the
/// number of steps after any run depends only on total elapsed time, not on how frames divided it.
class FixedStepScheduler {
public:
    struct Frame {
        int steps = 0;                       ///< Simulation steps to run before drawing.
        double interpolation = 0.0;          ///< Position between the last two steps, in [0, 1).
        std::chrono::nanoseconds dropped{0}; ///< Time discarded because the machine could not keep up.
    };

    /// `max_steps_per_frame` bounds catch-up after a stall so slow frames cannot cause slower ones.
    explicit FixedStepScheduler(int steps_per_second, int max_steps_per_frame = 8);

    /// Accounts for one frame. Negative elapsed time counts as zero.
    Frame advance(std::chrono::nanoseconds elapsed);

    /// How long before the end of the latest frame its step `step` ended, for step in [0, steps). Rounded up
    /// to a nanosecond, so that frame end minus age is the same moment however frames divide the time. After
    /// dropped time these are the latest steps, and the dropped time lies before the first.
    std::chrono::nanoseconds step_age(const Frame& frame, int step) const;

    /// Forgets accumulated time, for resuming after a pause or a load.
    void reset() { accumulated_ = 0; }

private:
    std::int64_t steps_per_second_;
    std::int64_t max_steps_;
    std::int64_t accumulated_ = 0; ///< Nanoseconds times steps_per_second_.
};

} // namespace circuit::core

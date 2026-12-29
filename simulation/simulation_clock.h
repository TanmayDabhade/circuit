#pragma once

#include <cstdint>

namespace circuit::simulation {

inline constexpr int kStepsPerSecond = 60;
inline constexpr double kStepSeconds = 1.0 / kStepsPerSecond;

/// Simulated time as a count of completed steps. Counting avoids the drift of summing 1/60 in floating point:
/// two machines at the same tick agree on the time exactly.
struct SimulationClock {
    std::uint64_t tick = 0;

    double seconds() const { return static_cast<double>(tick) / kStepsPerSecond; }
};

} // namespace circuit::simulation

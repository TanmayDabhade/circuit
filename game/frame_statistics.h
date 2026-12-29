#pragma once

#include <algorithm>
#include <chrono>
#include <optional>

namespace circuit::game {

/// Frame intervals summarized over windows of about one second.
class FrameStatistics {
public:
    struct Summary {
        double frames_per_second = 0.0;
        double mean_ms = 0.0;
        double worst_ms = 0.0;
    };

    /// Adds one frame interval. Returns a summary each time a window completes.
    std::optional<Summary> add(std::chrono::nanoseconds interval) {
        ++frames_;
        total_ += interval;
        worst_ = std::max(worst_, interval);
        if (total_ < std::chrono::seconds(1)) {
            return std::nullopt;
        }
        using Milliseconds = std::chrono::duration<double, std::milli>;
        const double mean_ms = Milliseconds(total_).count() / frames_;
        const Summary summary{1000.0 / mean_ms, mean_ms, Milliseconds(worst_).count()};
        *this = {};
        return summary;
    }

private:
    int frames_ = 0;
    std::chrono::nanoseconds total_{0};
    std::chrono::nanoseconds worst_{0};
};

} // namespace circuit::game

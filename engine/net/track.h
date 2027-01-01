#pragma once

#include "engine/net/protocol.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace circuit::net {

/// Another player's aircraft over the last second or so. Datagrams come late, twice, in the wrong order or
/// not at all, so it is drawn a moment in the past, between two states that have arrived.
class Track {
public:
    static constexpr double kDelayS = 0.12;     ///< Two lost states in a row do not show.
    static constexpr double kStraightOnS = 0.5; ///< How long it flies on without news, before it stops.
    static constexpr std::size_t kKept = 32;

    /// `now_s` is the time of arrival, on the clock that sample() gets too.
    void add(const State& state, double now_s);
    /// Where to draw it. Nothing before the first state.
    std::optional<State> sample(double now_s) const;
    /// The last state that was sent, if one has arrived.
    const State* latest() const { return states_.empty() ? nullptr : &states_.back(); }
    /// Since something arrived.
    double silence_s(double now_s) const { return now_s - arrived_s_; }

private:
    std::vector<State> states_; ///< By step.
    /// From the sender's clock to ours, with the shortest delay seen lately.
    double offset_s_ = 0.0;
    double arrived_s_ = 0.0;
};

} // namespace circuit::net

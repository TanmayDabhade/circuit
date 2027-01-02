#include "engine/net/track.h"

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace circuit::net {
namespace {

/// How fast the clock follows datagrams that take longer: for each of them, this part of the difference.
constexpr double kDrift = 0.02;
/// More than this is no delay but a sender that stood still, such as while it loaded.
constexpr double kStoodStillS = 1.0;
/// Farther than speed explains, by this much, is a new start and not a flight.
constexpr double kJumpM = 50.0;

double sent_s(const State& state) {
    return static_cast<double>(state.step) / kStateStepsPerSecond;
}

State between(const State& a, const State& b, double share) {
    const double span_s = sent_s(b) - sent_s(a);
    const glm::dvec3 from_m_s(a.velocity_ecef_m_s);
    const glm::dvec3 to_m_s(b.velocity_ecef_m_s);
    const glm::dvec3 way_m = b.position_ecef_m - a.position_ecef_m;
    State result = share < 0.5 ? a : b;
    if (glm::length(way_m) > kJumpM + (glm::length(from_m_s) + glm::length(to_m_s)) * span_s) {
        return result;
    }
    // Cubic Hermite, from the first position so that the large coordinates lose nothing.
    const double s = share;
    result.position_ecef_m = a.position_ecef_m + way_m * (s * s * (3.0 - 2.0 * s)) +
                             from_m_s * (span_s * s * (1.0 - s) * (1.0 - s)) -
                             to_m_s * (span_s * s * s * (1.0 - s));
    const auto part = static_cast<float>(share);
    result.velocity_ecef_m_s = glm::mix(a.velocity_ecef_m_s, b.velocity_ecef_m_s, part);
    result.ecef_from_body = glm::slerp(a.ecef_from_body, b.ecef_from_body, part);
    for (std::size_t i = 0; i < result.levers.size(); ++i) {
        result.levers.at(i) = glm::mix(a.levers.at(i), b.levers.at(i), part);
    }
    return result;
}

} // namespace

void Track::add(const State& state, double now_s) {
    const auto place = std::ranges::lower_bound(states_, state.step, {}, &State::step);
    if (place != states_.end() && place->step == state.step) {
        return; // Twice.
    }
    const double offset_s = now_s - sent_s(state);
    if (states_.empty() || offset_s < offset_s_ || offset_s > offset_s_ + kStoodStillS) {
        offset_s_ = offset_s;
    } else {
        offset_s_ += kDrift * (offset_s - offset_s_);
    }
    states_.insert(place, state);
    if (states_.size() > kKept) {
        states_.erase(states_.begin());
    }
    arrived_s_ = now_s;
}

std::optional<State> Track::sample(double now_s) const {
    if (states_.empty()) {
        return std::nullopt;
    }
    const double wanted_s = now_s - offset_s_ - kDelayS;
    const auto after =
        std::ranges::find_if(states_, [&](const State& each) { return sent_s(each) > wanted_s; });
    if (after == states_.begin()) {
        return states_.front();
    }
    const State& before = *std::prev(after);
    if (after != states_.end()) {
        return between(before, *after, (wanted_s - sent_s(before)) / (sent_s(*after) - sent_s(before)));
    }
    State result = before;
    const double on_s = std::min(wanted_s - sent_s(before), kStraightOnS);
    result.position_ecef_m += glm::dvec3(before.velocity_ecef_m_s) * on_s;
    return result;
}

} // namespace circuit::net

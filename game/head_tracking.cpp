#include "game/head_tracking.h"

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace circuit::game {
namespace {

// A head is never quite still, but the eyes hold on to what they look at, so its small movements are not
// noticed. On a screen they would shake the view. So the view follows the more slowly the closer it is to
// where the head points. All of these were chosen by calculation, not by published values.
/// A head that means to turn. Hides the steps between the 25 samples per second.
constexpr double kFollowTimeS = 0.04;
/// A head that only trembles. A lasting small movement still arrives.
constexpr double kHoldTimeS = 0.9;
constexpr double kTremblingRad = glm::radians(1.0);
constexpr double kTurningRad = glm::radians(4.0);
/// Beyond this from the middle the whole gain applies.
constexpr double kFullGainRad = glm::radians(20.0);
/// Without samples the view goes back slowly enough not to startle.
constexpr double kReturnTimeS = 0.4;

const glm::dvec3 kAhead(0.0, 0.0, -1.0);
const glm::dvec3 kUp(0.0, 1.0, 0.0);
const glm::dvec3 kRight(1.0, 0.0, 0.0);

double right_of(const glm::dvec3& direction) {
    return std::atan2(direction.x, -direction.z);
}

double follow_time_s(double distance_rad) {
    const double turning = glm::smoothstep(kTremblingRad, kTurningRad, distance_rad);
    return kHoldTimeS * std::pow(kFollowTimeS / kHoldTimeS, turning);
}

/// Follows the head one to one in the middle, where the player reads instruments, and more to the sides.
HeadTracking::Turn enlarged(HeadTracking::Turn turn, double gain) {
    const double from_middle = std::hypot(turn.right_rad, turn.up_rad);
    const double factor = glm::mix(1.0, gain, glm::smoothstep(0.0, kFullGainRad, from_middle));
    turn.right_rad *= factor;
    turn.up_rad *= factor;
    return turn;
}

/// The angles of a head from where it was at `ahead`.
HeadTracking::Turn turn_between(const glm::dquat& ahead, const glm::dquat& now) {
    // The headphones sit in the ears at an angle of their own. Their rotation between two moments, seen in
    // the upright frame, does not contain it; only the heading has to be taken out.
    const glm::dquat heading = glm::angleAxis(-right_of(ahead * kAhead), kUp);
    const glm::dquat turned = glm::inverse(heading) * now * glm::inverse(ahead) * heading;
    const glm::dvec3 looks = turned * kAhead;
    HeadTracking::Turn turn;
    turn.right_rad = right_of(looks);
    turn.up_rad = std::asin(std::clamp(looks.y, -1.0, 1.0));
    const glm::dvec3 right_ear =
        glm::inverse(glm::angleAxis(-turn.right_rad, kUp) * glm::angleAxis(turn.up_rad, kRight)) * turned *
        kRight;
    turn.tilt_right_rad = std::atan2(-right_ear.y, right_ear.x);
    return turn;
}

} // namespace

void HeadTracking::update(const std::optional<glm::dquat>& attitude, double gain, double elapsed_s) {
    latest_ = attitude;
    Turn target;
    if (attitude) {
        if (!ahead_) {
            ahead_ = attitude;
        }
        target = turn_between(*ahead_, *attitude);
    } else {
        ahead_.reset(); // When samples come again, their heading may start elsewhere.
    }
    const glm::dvec3 way(target.right_rad - steady_.right_rad, target.up_rad - steady_.up_rad,
                         target.tilt_right_rad - steady_.tilt_right_rad);
    const double share =
        1.0 - std::exp(-elapsed_s / (attitude ? follow_time_s(glm::length(way)) : kReturnTimeS));
    steady_.right_rad += way.x * share;
    steady_.up_rad += way.y * share;
    steady_.tilt_right_rad += way.z * share;
    turn_ = enlarged(steady_, gain);
}

void HeadTracking::recenter() {
    ahead_ = latest_;
    steady_ = {};
    turn_ = {};
}

} // namespace circuit::game

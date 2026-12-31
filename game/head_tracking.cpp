#include "game/head_tracking.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace circuit::game {
namespace {

/// The headphones send 25 samples per second. This hides the steps between them and adds little delay.
constexpr double kFollowTimeS = 0.04;
/// Without samples the view goes back slowly enough not to startle.
constexpr double kReturnTimeS = 0.4;

const glm::dvec3 kAhead(0.0, 0.0, -1.0);
const glm::dvec3 kUp(0.0, 1.0, 0.0);
const glm::dvec3 kRight(1.0, 0.0, 0.0);

double right_of(const glm::dvec3& direction) {
    return std::atan2(direction.x, -direction.z);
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
        target.right_rad *= gain;
        target.up_rad *= gain;
    } else {
        ahead_.reset(); // When samples come again, their heading may start elsewhere.
    }
    const double share = 1.0 - std::exp(-elapsed_s / (attitude ? kFollowTimeS : kReturnTimeS));
    turn_.right_rad += (target.right_rad - turn_.right_rad) * share;
    turn_.up_rad += (target.up_rad - turn_.up_rad) * share;
    turn_.tilt_right_rad += (target.tilt_right_rad - turn_.tilt_right_rad) * share;
}

void HeadTracking::recenter() {
    ahead_ = latest_;
    turn_ = {};
}

} // namespace circuit::game

#include "game/pilot_head.h"

#include "game/cockpit_layout.h"

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace circuit::game {
namespace {

/// To the side a head turns 80 degrees; the shoulders and the eyes give the rest, enough to see the tail.
constexpr double kFarthestTurnRad = glm::radians(160.0);
constexpr double kFarthestUpRad = glm::radians(85.0);
constexpr double kFarthestDownRad = glm::radians(80.0);
constexpr double kNarrowestFovRad = glm::radians(15.0);
constexpr double kWidestFovRad = glm::radians(85.0);
constexpr double kFovPerWheelStep = 0.9;
/// At the usual field of view. Closer, the picture moves as fast under the pointer.
constexpr double kRadiansPerPoint = 0.003;
constexpr double kLeanSpeedMS = 0.35;

} // namespace

void PilotHead::update(const input::InputState& input, double elapsed_s) {
    using input::Key;
    if (input.pressed(Key::kR)) {
        recenter();
    }
    if (input.wheel() != 0.0F) {
        vertical_fov_rad_ =
            std::clamp(vertical_fov_rad_ * std::pow(kFovPerWheelStep, static_cast<double>(input.wheel())),
                       kNarrowestFovRad, kWidestFovRad);
    }
    if (input.orbit_button()) {
        const glm::dvec2 turn =
            glm::dvec2(input.mouse_motion()) * kRadiansPerPoint * (vertical_fov_rad_ / kNormalFovRad);
        right_rad_ = std::clamp(right_rad_ + turn.x, -kFarthestTurnRad, kFarthestTurnRad);
        up_rad_ = std::clamp(up_rad_ - turn.y, -kFarthestDownRad, kFarthestUpRad);
    }
    const glm::dvec3 lean(input.axis(Key::kA, Key::kD), input.axis(Key::kQ, Key::kE),
                          input.axis(Key::kW, Key::kS));
    lean_m_ = glm::clamp(lean_m_ + lean * kLeanSpeedMS * elapsed_s, kLowestLeanM, kHighestLeanM);
}

void PilotHead::recenter() {
    HeadTracking tracking = tracking_;
    tracking.recenter();
    *this = PilotHead();
    tracking_ = tracking;
}

glm::dvec3 PilotHead::eye_body_m() const {
    return kPilotEyeBodyM + lean_m_;
}

glm::dvec3 PilotHead::direction_body(glm::dvec2 pixel, glm::dvec2 window_px) const {
    const double scale = std::tan(vertical_fov_rad_ / 2.0) / (window_px.y / 2.0);
    const glm::dvec2 from_middle = (pixel - window_px / 2.0) * scale;
    return glm::normalize(glm::dvec3(body_from_eye() * glm::dvec4(from_middle.x, -from_middle.y, -1.0, 0.0)));
}

glm::dmat4 PilotHead::body_from_eye() const {
    const glm::dmat4 placed = glm::translate(glm::dmat4(1.0), eye_body_m());
    const HeadTracking::Turn& tracked = tracking_.turn();
    const double right = std::clamp(right_rad_ + tracked.right_rad, -kFarthestTurnRad, kFarthestTurnRad);
    const double up = std::clamp(up_rad_ + tracked.up_rad, -kFarthestDownRad, kFarthestUpRad);
    const glm::dmat4 turned = glm::rotate(placed, -right, glm::dvec3(0.0, 1.0, 0.0));
    const glm::dmat4 nodded = glm::rotate(turned, up, glm::dvec3(1.0, 0.0, 0.0));
    return glm::rotate(nodded, -tracked.tilt_right_rad, glm::dvec3(0.0, 0.0, 1.0));
}

} // namespace circuit::game

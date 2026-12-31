#include "game/orbit_camera.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/ext/matrix_transform.hpp>
#include <glm/trigonometric.hpp>

namespace circuit::game {
namespace {

struct FixedView {
    std::string_view name;
    input::Key key;
    double azimuth_deg;
    double elevation_deg;
    double distance_m;
};

// From the direction of the nose, so the camera at azimuth 0 sees it.
constexpr std::array<FixedView, 7> kViews = {{
    {"quarter", input::Key::k1, -38.0, 12.0, 19.0},
    {"left", input::Key::k2, -90.0, 4.0, 21.0},
    {"right", input::Key::k3, 90.0, 4.0, 21.0},
    {"front", input::Key::k4, 0.0, 6.0, 17.0},
    {"rear", input::Key::k5, 180.0, 10.0, 19.0},
    {"top", input::Key::k6, 180.0, 88.0, 26.0},
    {"runway", input::Key::k7, 180.0, 9.0, 160.0},
}};

constexpr double kRadiansPerPoint = 0.006;
constexpr double kZoomPerWheelStep = 0.88;
constexpr double kNearestM = 3.0;
constexpr double kFarthestM = 5000.0;
constexpr double kLowestCameraM = 0.4;
/// Straight up or down leaves "up" undefined.
constexpr double kSteepestRad = glm::radians(89.0);

} // namespace

OrbitCamera::OrbitCamera(const glm::dvec3& subject, double heading_rad)
    : subject_(subject), heading_rad_(heading_rad), target_(subject) {
    select_view(kViews.front().name);
}

bool OrbitCamera::has_view(std::string_view name) {
    return std::ranges::any_of(kViews, [&](const FixedView& view) { return view.name == name; });
}

void OrbitCamera::select_view(std::string_view name) {
    for (const FixedView& view : kViews) {
        if (view.name == name) {
            target_ = subject_;
            azimuth_rad_ = heading_rad_ + glm::radians(view.azimuth_deg);
            elevation_rad_ = glm::radians(view.elevation_deg);
            distance_m_ = view.distance_m;
        }
    }
}

bool OrbitCamera::selects_view(const input::InputState& input) {
    return input.pressed(input::Key::kR) ||
           std::ranges::any_of(kViews, [&](const FixedView& view) { return input.pressed(view.key); });
}

void OrbitCamera::follow(const glm::dvec3& subject, double heading_rad) {
    heading_rad_ = heading_rad;
    target_ += subject - subject_;
    subject_ = subject;
}

void OrbitCamera::carry(const glm::dmat4& new_from_old) {
    target_ = glm::dvec3(new_from_old * glm::dvec4(target_, 1.0));
    subject_ = glm::dvec3(new_from_old * glm::dvec4(subject_, 1.0));
}

void OrbitCamera::update(const input::InputState& input, double elapsed_s, const GroundHeight& ground) {
    using input::Key;
    for (const FixedView& view : kViews) {
        if (input.pressed(view.key)) {
            select_view(view.name);
        }
    }
    if (input.pressed(Key::kR)) {
        select_view(kViews.front().name);
    }
    if (input.orbit_button()) {
        azimuth_rad_ += static_cast<double>(input.mouse_motion().x) * kRadiansPerPoint;
        elevation_rad_ += static_cast<double>(input.mouse_motion().y) * kRadiansPerPoint;
    }
    distance_m_ *= std::pow(kZoomPerWheelStep, static_cast<double>(input.wheel()));
    distance_m_ = std::clamp(distance_m_, kNearestM, kFarthestM);

    // Panning covers the visible scale at any zoom, along the ground as seen from the camera.
    const double pan_m = distance_m_ * elapsed_s * (input.down(Key::kShift) ? 4.0 : 1.0);
    const glm::dvec3 forward(-std::sin(azimuth_rad_), 0.0, std::cos(azimuth_rad_));
    const glm::dvec3 right(-forward.z, 0.0, forward.x);
    target_ += forward * (static_cast<double>(input.axis(Key::kS, Key::kW)) * pan_m);
    target_ += right * (static_cast<double>(input.axis(Key::kA, Key::kD)) * pan_m);
    target_.y += static_cast<double>(input.axis(Key::kQ, Key::kE)) * pan_m;
    target_.y = std::max(target_.y, ground(target_));

    // Keep the camera above the ground by limiting how far it can swing down.
    elevation_rad_ = std::clamp(elevation_rad_, -kSteepestRad, kSteepestRad);
    const double floor_m = ground(position()) + kLowestCameraM;
    const double lowest = std::asin(std::clamp((floor_m - target_.y) / distance_m_, -1.0, 1.0));
    elevation_rad_ = std::clamp(elevation_rad_, std::max(lowest, -kSteepestRad), kSteepestRad);
}

glm::dvec3 OrbitCamera::position() const {
    const double horizontal = std::cos(elevation_rad_) * distance_m_;
    return target_ + glm::dvec3(std::sin(azimuth_rad_) * horizontal, std::sin(elevation_rad_) * distance_m_,
                                -std::cos(azimuth_rad_) * horizontal);
}

rendering::CameraView OrbitCamera::view() const {
    rendering::CameraView view;
    view.render_from_camera = glm::inverse(glm::lookAt(position(), target_, glm::dvec3(0.0, 1.0, 0.0)));
    view.vertical_fov_rad = glm::radians(40.0);
    return view;
}

} // namespace circuit::game

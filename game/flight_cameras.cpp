#include "game/flight_cameras.h"

#include <algorithm>
#include <cmath>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <utility>

namespace circuit::game {
namespace {

constexpr glm::dvec3 kWorldUp{0.0, 1.0, 0.0};
constexpr double kFieldOfViewRad = glm::radians(40.0);

// Chase camera: 20.6 m from the origin, which leaves 12 m of air around the airframe.
constexpr double kChaseBehindM = 20.0;
constexpr double kChaseAboveM = 5.0;
constexpr double kChaseAimAboveM = 2.0; ///< Puts the aircraft below the middle, so the view ahead is free.
constexpr double kChaseTurnTimeS = 0.25;
constexpr double kChaseLevelTimeS = 0.8;

// Fly-by camera. Beside the path by more than the airframe's radius; the rest is taste.
constexpr double kFlyByAsideM = 25.0;
constexpr double kFlyByAboveM = 2.0;
constexpr double kFlyByLeadTimeS = 3.0;
constexpr double kFlyByNearestLeadM = 40.0;
constexpr double kFlyByFarthestLeadM = 900.0;
constexpr double kFlyByFramedM = 24.0; ///< Height of the picture at the aircraft, until the zoom ends.
constexpr double kFlyByNarrowestRad = glm::radians(3.0);

/// The pilot can lean to within a few centimetres of a panel.
constexpr double kCockpitNearM = 0.05;

/// The shortest turn from one unit vector to another. Opposite vectors turn about `spare_axis`.
glm::dquat turn_between(const glm::dvec3& from, const glm::dvec3& to, const glm::dvec3& spare_axis,
                        double fraction) {
    const glm::dvec3 cross = glm::cross(from, to);
    const double sine = glm::length(cross);
    const double angle = std::atan2(sine, glm::dot(from, to));
    return glm::angleAxis(angle * fraction, sine > 1e-9 ? cross / sine : spare_axis);
}

/// Clockwise from north.
double heading_rad(const AircraftPose& aircraft) {
    const glm::dvec3 nose = aircraft.render_from_body * glm::dvec3(0.0, 0.0, -1.0);
    return std::atan2(nose.x, -nose.z);
}

/// How much of a remaining error disappears in `elapsed_s`. Many short frames give the same as one long one.
double decay(double elapsed_s, double time_constant_s) {
    return 1.0 - std::exp(-std::max(elapsed_s, 0.0) / time_constant_s);
}

/// The nearest unit vector to `up` at a right angle to `forward`; any such vector if the two are parallel.
glm::dvec3 square_up(const glm::dvec3& forward, const glm::dvec3& up) {
    const glm::dvec3 square = up - forward * glm::dot(up, forward);
    if (glm::length(square) > 1e-6) {
        return glm::normalize(square);
    }
    const glm::dvec3 other =
        std::abs(forward.x) < 0.7 ? glm::dvec3(1.0, 0.0, 0.0) : glm::dvec3(0.0, 0.0, 1.0);
    return glm::normalize(other - forward * glm::dot(other, forward));
}

rendering::CameraView look(const glm::dvec3& from, const glm::dvec3& at, const glm::dvec3& up,
                           double fov_rad) {
    const glm::dvec3 forward = glm::normalize(at - from);
    rendering::CameraView view;
    view.render_from_camera = glm::inverse(glm::lookAt(from, at, square_up(forward, up)));
    view.vertical_fov_rad = fov_rad;
    return view;
}

/// Lifts a camera out of the ground without bringing it closer to the aircraft: what the offset loses in
/// depth it gains sideways. On a slope that can end above other, higher ground; then it goes up.
glm::dvec3 above_ground(const glm::dvec3& aircraft_m, const glm::dvec3& offset_m,
                        const GroundHeight& ground) {
    const double lowest = ground(aircraft_m + offset_m) + kLowestCameraM - aircraft_m.y;
    if (offset_m.y >= lowest) {
        return offset_m;
    }
    const double distance = glm::length(offset_m);
    const glm::dvec3 level(offset_m.x, 0.0, offset_m.z);
    const glm::dvec3 aside = glm::length(level) > 1e-6 ? glm::normalize(level) : glm::dvec3(0.0, 0.0, 1.0);
    const double level_m = std::sqrt(std::max(distance * distance - lowest * lowest, 0.0));
    glm::dvec3 raised = aside * level_m + glm::dvec3(0.0, lowest, 0.0);
    raised.y = std::max(raised.y, ground(aircraft_m + raised) + kLowestCameraM - aircraft_m.y);
    return raised;
}

} // namespace

void ChaseCamera::reset(const AircraftPose& aircraft) {
    forward_ = aircraft.render_from_body * glm::dvec3(0.0, 0.0, -1.0);
    // Close to the vertical "up" is the aircraft's own.
    up_ = square_up(forward_, std::abs(forward_.y) < 0.99
                                  ? kWorldUp
                                  : aircraft.render_from_body * glm::dvec3(0.0, 1.0, 0.0));
}

void ChaseCamera::update(const AircraftPose& aircraft, double elapsed_s) {
    const glm::dvec3 nose = aircraft.render_from_body * glm::dvec3(0.0, 0.0, -1.0);
    const glm::dquat turn = turn_between(forward_, nose, up_, decay(elapsed_s, kChaseTurnTimeS));
    forward_ = glm::normalize(turn * forward_);
    up_ = square_up(forward_, turn * up_);

    // Right the horizon by rolling. Near the vertical there is no horizon to right, so the pull fades out
    // there and a loop does not spin the picture.
    const glm::dvec3 level_up = kWorldUp - forward_ * forward_.y;
    const double pull = glm::length(level_up);
    const double roll = std::atan2(glm::dot(glm::cross(up_, level_up), forward_), glm::dot(up_, level_up));
    up_ = glm::normalize(glm::angleAxis(roll * decay(elapsed_s * pull * pull, kChaseLevelTimeS), forward_) *
                         up_);
}

void ChaseCamera::carry(const glm::dmat4& new_from_old) {
    forward_ = glm::normalize(glm::dmat3(new_from_old) * forward_);
    up_ = square_up(forward_, glm::dmat3(new_from_old) * up_);
}

rendering::CameraView ChaseCamera::view(const AircraftPose& aircraft, const GroundHeight& ground) const {
    const glm::dvec3 wanted = up_ * kChaseAboveM - forward_ * kChaseBehindM;
    const glm::dvec3 offset = above_ground(aircraft.position_m, wanted, ground);
    // Turn "up" with the offset, or it could end up along the line of sight.
    const glm::dvec3 up = turn_between(glm::normalize(wanted), glm::normalize(offset), up_, 1.0) * up_;
    return look(aircraft.position_m + offset, aircraft.position_m + up * kChaseAimAboveM, up,
                kFieldOfViewRad);
}

void FlyByCamera::carry(const glm::dmat4& new_from_old) {
    position_m_ = glm::dvec3(new_from_old * glm::dvec4(position_m_, 1.0));
}

void FlyByCamera::reset(const AircraftPose& aircraft, const GroundHeight& ground) {
    const double speed = glm::length(aircraft.velocity_m_s);
    const glm::dvec3 path =
        speed > 1.0 ? aircraft.velocity_m_s / speed : aircraft.render_from_body * glm::dvec3(0.0, 0.0, -1.0);
    const double lead = std::clamp(speed * kFlyByLeadTimeS, kFlyByNearestLeadM, kFlyByFarthestLeadM);
    const glm::dvec3 right(-path.z, 0.0, path.x);
    const glm::dvec3 aside = glm::length(right) > 1e-6 ? glm::normalize(right) : glm::dvec3(1.0, 0.0, 0.0);
    position_m_ = aircraft.position_m + path * lead + aside * kFlyByAsideM + kWorldUp * kFlyByAboveM;
    // Raising it cannot bring it closer than kFlyByAsideM, which is measured along the ground.
    position_m_.y = std::max(position_m_.y, ground(position_m_) + kFlyByAboveM);
    farthest_m_ = 1.2 * glm::length(position_m_ - aircraft.position_m);
}

void FlyByCamera::update(const AircraftPose& aircraft, const GroundHeight& ground) {
    const double distance = glm::length(position_m_ - aircraft.position_m);
    if (distance > farthest_m_ || distance < 1.5 * kAirframeRadiusM) {
        reset(aircraft, ground);
    }
}

rendering::CameraView FlyByCamera::view(const AircraftPose& aircraft) const {
    const double distance = glm::length(position_m_ - aircraft.position_m);
    const double fov =
        std::clamp(2.0 * std::atan(0.5 * kFlyByFramedM / distance), kFlyByNarrowestRad, kFieldOfViewRad);
    return look(position_m_, aircraft.position_m, kWorldUp, fov);
}

rendering::CameraView cockpit_view(const AircraftPose& aircraft, const PilotHead& head,
                                   const GroundHeight& ground) {
    glm::dvec3 eye = aircraft.position_m + aircraft.render_from_body * head.eye_body_m();
    // Only an aircraft that has hit the ground nose first or on its back can bring the eye this low.
    eye.y = std::max(eye.y, ground(eye) + kLowestCameraM);
    rendering::CameraView view;
    view.render_from_camera = glm::translate(glm::dmat4(1.0), eye) *
                              glm::mat4_cast(aircraft.render_from_body) *
                              glm::dmat4(glm::dmat3(head.body_from_eye()));
    view.vertical_fov_rad = head.vertical_fov_rad();
    view.near_m = kCockpitNearM;
    return view;
}

FlightCameras::FlightCameras(const AircraftPose& aircraft, GroundHeight ground,
                             const glm::dvec3& pilot_eye_body_m)
    : ground_(std::move(ground)), aircraft_(aircraft),
      inspection_(aircraft.position_m, heading_rad(aircraft)), head_(pilot_eye_body_m) {}

bool FlightCameras::has_view(std::string_view name) {
    return name == "chase" || name == "cockpit" || name == "flyby" || OrbitCamera::has_view(name);
}

void FlightCameras::select_view(std::string_view name) {
    if (name == "chase") {
        select_mode(Mode::kChase);
    } else if (name == "cockpit") {
        select_mode(Mode::kCockpit);
    } else if (name == "flyby") {
        select_mode(Mode::kFlyBy);
    } else if (OrbitCamera::has_view(name)) {
        select_mode(Mode::kInspection);
        inspection_.select_view(name);
    }
}

void FlightCameras::select_mode(Mode mode) {
    if (mode == Mode::kChase) {
        chase_.reset(aircraft_);
    } else if (mode == Mode::kFlyBy) {
        fly_by_.reset(aircraft_, ground_);
    }
    mode_ = mode;
}

void FlightCameras::update(const input::InputState& input, double elapsed_s, const AircraftPose& aircraft) {
    using input::Key;
    aircraft_ = aircraft;
    inspection_.follow(aircraft.position_m, heading_rad(aircraft));
    if (input.pressed(Key::k8)) {
        select_mode(Mode::kChase);
    } else if (input.pressed(Key::k9)) {
        select_mode(Mode::kCockpit);
    } else if (input.pressed(Key::k0)) {
        select_mode(Mode::kFlyBy);
    } else if (OrbitCamera::selects_view(input) && !(mode_ == Mode::kCockpit && input.pressed(Key::kR))) {
        select_mode(Mode::kInspection);
    }
    switch (mode_) {
    case Mode::kInspection:
        inspection_.update(input, elapsed_s, ground_);
        break;
    case Mode::kChase:
        chase_.update(aircraft, elapsed_s);
        break;
    case Mode::kFlyBy:
        fly_by_.update(aircraft, ground_);
        break;
    case Mode::kCockpit:
        head_.update(input, elapsed_s);
        break;
    }
}

void FlightCameras::carry(const glm::dmat4& new_from_old) {
    inspection_.carry(new_from_old);
    chase_.carry(new_from_old);
    fly_by_.carry(new_from_old);
}

void FlightCameras::jump_to(const AircraftPose& aircraft) {
    aircraft_ = aircraft;
    chase_.reset(aircraft);
    fly_by_.reset(aircraft, ground_);
}

rendering::CameraView FlightCameras::view() const {
    switch (mode_) {
    case Mode::kChase:
        return chase_.view(aircraft_, ground_);
    case Mode::kCockpit:
        return cockpit_view(aircraft_, head_, ground_);
    case Mode::kFlyBy:
        return fly_by_.view(aircraft_);
    case Mode::kInspection:
        break;
    }
    return inspection_.view();
}

} // namespace circuit::game

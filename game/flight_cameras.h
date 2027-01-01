#pragma once

#include "engine/input/input_state.h"
#include "engine/rendering/camera_view.h"
#include "game/aircraft_pose.h"
#include "game/orbit_camera.h"
#include "game/pilot_head.h"

#include <glm/vec3.hpp>
#include <string_view>

namespace circuit::game {

/// No part of any aircraft is farther from its origin. The nose of the F-22A is, 11.21 m: tests/ measure it.
inline constexpr double kAirframeRadiusM = 11.3;
/// Every camera stays at least this far above the ground.
inline constexpr double kLowestCameraM = 0.4;

/// Follows from behind and above, turning a little later than the aircraft. It keeps a constant distance, so
/// it cannot enter the airframe, and tilts with loops but not with banks.
class ChaseCamera {
public:
    /// Goes straight to its place behind the aircraft.
    void reset(const AircraftPose& aircraft);
    void update(const AircraftPose& aircraft, double elapsed_s);
    void carry(const glm::dmat4& new_from_old);
    rendering::CameraView view(const AircraftPose& aircraft, const GroundHeight& ground = flat_ground) const;

private:
    glm::dvec3 forward_{0.0, 0.0, -1.0}; ///< Unit length; follows the nose.
    glm::dvec3 up_{0.0, 1.0, 0.0};       ///< Unit length, at a right angle to forward_.
};

/// Stands beside the flight path ahead of the aircraft, watches it pass, then moves ahead again.
class FlyByCamera {
public:
    void reset(const AircraftPose& aircraft, const GroundHeight& ground = flat_ground);
    void update(const AircraftPose& aircraft, const GroundHeight& ground = flat_ground);
    void carry(const glm::dmat4& new_from_old);
    rendering::CameraView view(const AircraftPose& aircraft) const;

private:
    glm::dvec3 position_m_{0.0};
    double farthest_m_ = 0.0;
};

/// The pilot's view.
rendering::CameraView cockpit_view(const AircraftPose& aircraft, const PilotHead& head = {},
                                   const GroundHeight& ground = flat_ground);

/// All cameras of the game and the keys that choose between them: 1 to 7 and R for the inspection camera, 8
/// chase, 9 cockpit, 0 fly-by. In the cockpit R recentres the pilot's head instead.
class FlightCameras {
public:
    explicit FlightCameras(const AircraftPose& aircraft, GroundHeight ground = flat_ground,
                           const glm::dvec3& pilot_eye_body_m = kPilotEyeBodyM);

    static bool has_view(std::string_view name);
    /// Unknown names are ignored; check with has_view().
    void select_view(std::string_view name);

    /// The render frame has moved. Call before update().
    void carry(const glm::dmat4& new_from_old);

    /// The aircraft was moved to another place: go there at once, without following.
    void jump_to(const AircraftPose& aircraft);

    /// Call once per drawn frame, with the pose that is drawn.
    void update(const input::InputState& input, double elapsed_s, const AircraftPose& aircraft);
    /// The player's head, in every view, so that it is known when the cockpit is chosen. Once per frame.
    void track_head(const std::optional<glm::dquat>& attitude, double gain, double elapsed_s) {
        head_.track(attitude, gain, elapsed_s);
    }
    rendering::CameraView view() const;
    /// The pilot's head, if the view is from there.
    const PilotHead* pilot() const { return mode_ == Mode::kCockpit ? &head_ : nullptr; }

private:
    enum class Mode { kInspection, kChase, kCockpit, kFlyBy };

    void select_mode(Mode mode);

    GroundHeight ground_;
    Mode mode_ = Mode::kInspection;
    AircraftPose aircraft_;
    OrbitCamera inspection_;
    ChaseCamera chase_;
    FlyByCamera fly_by_;
    PilotHead head_;
};

} // namespace circuit::game

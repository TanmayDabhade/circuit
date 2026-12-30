#pragma once

#include "engine/input/input_state.h"
#include "engine/rendering/camera_view.h"
#include "game/aircraft_pose.h"
#include "game/orbit_camera.h"

#include <glm/vec3.hpp>
#include <string_view>

namespace circuit::game {

/// No part of the F-16C is farther than 8.21 m from its origin, measured from the vertices of f16c_lod0.glb.
inline constexpr double kAirframeRadiusM = 8.3;
/// Every camera stays at least this far above the ground, which is the plane y = 0.
inline constexpr double kLowestCameraM = 0.4;

/// Follows from behind and above, turning a little later than the aircraft. It keeps a constant distance, so
/// it cannot enter the airframe, and tilts with loops but not with banks.
class ChaseCamera {
public:
    /// Goes straight to its place behind the aircraft.
    void reset(const AircraftPose& aircraft);
    void update(const AircraftPose& aircraft, double elapsed_s);
    rendering::CameraView view(const AircraftPose& aircraft) const;

private:
    glm::dvec3 forward_{0.0, 0.0, -1.0}; ///< Unit length; follows the nose.
    glm::dvec3 up_{0.0, 1.0, 0.0};       ///< Unit length, at a right angle to forward_.
};

/// Stands beside the flight path ahead of the aircraft, watches it pass, then moves ahead again.
class FlyByCamera {
public:
    void reset(const AircraftPose& aircraft);
    void update(const AircraftPose& aircraft);
    rendering::CameraView view(const AircraftPose& aircraft) const;

private:
    glm::dvec3 position_m_{0.0};
    double farthest_m_ = 0.0;
};

/// The pilot's view.
rendering::CameraView cockpit_view(const AircraftPose& aircraft);

/// All cameras of the game and the keys that choose between them: 1 to 7 and R for the inspection camera, 8
/// chase, 9 cockpit, 0 fly-by.
class FlightCameras {
public:
    explicit FlightCameras(const AircraftPose& aircraft);

    static bool has_view(std::string_view name);
    /// Unknown names are ignored; check with has_view().
    void select_view(std::string_view name);

    /// The aircraft was moved to another place: go there at once, without following.
    void jump_to(const AircraftPose& aircraft);

    /// Call once per drawn frame, with the pose that is drawn.
    void update(const input::InputState& input, double elapsed_s, const AircraftPose& aircraft);
    rendering::CameraView view() const;

private:
    enum class Mode { kInspection, kChase, kCockpit, kFlyBy };

    void select_mode(Mode mode);

    Mode mode_ = Mode::kInspection;
    AircraftPose aircraft_;
    OrbitCamera inspection_;
    ChaseCamera chase_;
    FlyByCamera fly_by_;
};

} // namespace circuit::game

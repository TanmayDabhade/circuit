#pragma once

#include "engine/input/input_state.h"
#include "engine/rendering/camera_view.h"

#include <functional>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <string_view>

namespace circuit::game {

/// Height of the ground, y, below or above a place in the render frame.
using GroundHeight = std::function<double(const glm::dvec3&)>;
inline double flat_ground(const glm::dvec3& /*position_m*/) {
    return 0.0;
}

/// Inspection camera that circles a target point in the render frame.
/// Drag to orbit, wheel to zoom, WASD and Q/E to move the target, 1-7 for fixed views, R to reset.
class OrbitCamera {
public:
    /// `subject` is the point the fixed views look at. They are named as seen from its nose, which points to
    /// `heading_rad`, clockwise from north.
    explicit OrbitCamera(const glm::dvec3& subject, double heading_rad = 0.0);

    static bool has_view(std::string_view name);
    /// Unknown names are ignored; check with has_view().
    void select_view(std::string_view name);

    /// True if a key for a fixed view or the reset went down in this frame.
    static bool selects_view(const input::InputState& input);

    /// Moves the camera along with the subject. It does not turn with it until the next fixed view.
    void follow(const glm::dvec3& subject, double heading_rad = 0.0);
    /// The render frame has moved.
    void carry(const glm::dmat4& new_from_old);

    void update(const input::InputState& input, double elapsed_s, const GroundHeight& ground = flat_ground);

    rendering::CameraView view() const;
    glm::dvec3 position() const;

private:
    glm::dvec3 subject_;
    double heading_rad_;
    glm::dvec3 target_;
    double azimuth_rad_ = 0.0;   ///< Compass direction from the target to the camera.
    double elevation_rad_ = 0.0; ///< Angle of the camera above the target's horizon.
    double distance_m_ = 20.0;
};

} // namespace circuit::game

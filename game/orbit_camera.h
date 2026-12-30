#pragma once

#include "engine/input/input_state.h"
#include "engine/rendering/camera_view.h"

#include <glm/vec3.hpp>
#include <string_view>

namespace circuit::game {

/// Inspection camera that circles a target point in the render frame.
/// Drag to orbit, wheel to zoom, WASD and Q/E to move the target, 1-7 for fixed views, R to reset.
class OrbitCamera {
public:
    /// `subject` is the point the fixed views look at.
    explicit OrbitCamera(const glm::dvec3& subject);

    static bool has_view(std::string_view name);
    /// Unknown names are ignored; check with has_view().
    void select_view(std::string_view name);

    /// True if a key for a fixed view or the reset went down in this frame.
    static bool selects_view(const input::InputState& input);

    /// Moves the camera along with the subject.
    void follow(const glm::dvec3& subject);

    void update(const input::InputState& input, double elapsed_s);

    rendering::CameraView view() const;
    glm::dvec3 position() const;

private:
    glm::dvec3 subject_;
    glm::dvec3 target_;
    double azimuth_rad_ = 0.0;   ///< Compass direction from the target to the camera.
    double elevation_rad_ = 0.0; ///< Angle of the camera above the target's horizon.
    double distance_m_ = 20.0;
};

} // namespace circuit::game

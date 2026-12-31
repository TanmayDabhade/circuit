#pragma once

#include <glm/mat4x4.hpp>

namespace circuit::rendering {

/// Where the picture is taken from. The camera looks along its own -Z with +Y up, in the render frame.
struct CameraView {
    glm::dmat4 render_from_camera{1.0};
    double vertical_fov_rad = 0.8;
    double near_m = 0.2; ///< Nothing closer to the eye is drawn.
};

} // namespace circuit::rendering

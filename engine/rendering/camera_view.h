#pragma once

#include <glm/mat4x4.hpp>

namespace circuit::rendering {

/// Where the picture is taken from. The camera looks along its own -Z with +Y up, in the render frame.
struct CameraView {
    glm::dmat4 render_from_camera{1.0};
    double vertical_fov_rad = 0.8;
    double near_m = 0.2; ///< Nothing closer to the eye is drawn.

    /// Things that are entirely farther away than this may be left out; the depth range itself is infinite.
    /// Filament keeps 1 + 2 near / far in single precision, whose steps near one are 1.2e-7. If that rounds
    /// to one, the limit is not a number: ARM processors then leave everything out, and Intel's nothing.
    double far_m() const { return near_m * 5e6; }
};

} // namespace circuit::rendering

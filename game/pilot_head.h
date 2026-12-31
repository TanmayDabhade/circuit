#pragma once

#include "engine/input/input_state.h"

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace circuit::game {

/// The pilot's head in the cockpit. Dragging the mouse turns it, W A S D Q E lean it, the wheel looks closer
/// and R puts it back. It stays under the canopy.
class PilotHead {
public:
    /// How far the eye can move from kPilotEyeBodyM, in body axes: x right, y up, z back.
    static constexpr glm::dvec3 kLowestLeanM{-0.17, -0.30, -0.32};
    static constexpr glm::dvec3 kHighestLeanM{0.17, 0.10, 0.06};

    void update(const input::InputState& input, double elapsed_s);
    void recenter();

    /// Where the eye is and which way it looks: -z ahead, +y up.
    glm::dmat4 body_from_eye() const;
    glm::dvec3 eye_body_m() const;
    /// Unit direction in body axes that is seen at a pixel of the window, counted from its top left.
    glm::dvec3 direction_body(glm::dvec2 pixel, glm::dvec2 window_px) const;
    double vertical_fov_rad() const { return vertical_fov_rad_; }

private:
    static constexpr double kNormalFovRad = 1.047197551196598; ///< 60 degrees.

    glm::dvec3 lean_m_{0.0}; ///< From kPilotEyeBodyM.
    double right_rad_ = 0.0; ///< Turned to the right.
    double up_rad_ = -0.10;  ///< Looks a little down, so that the instruments are in view.
    double vertical_fov_rad_ = kNormalFovRad;
};

} // namespace circuit::game

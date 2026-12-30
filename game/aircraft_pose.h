#pragma once

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace circuit::game {

/// Where the aircraft is drawn in this frame, in the render frame. Cameras must use this and not the
/// simulation state: the picture lies between two steps, and a camera on a step would make the aircraft
/// shake.
struct AircraftPose {
    glm::dvec3 position_m{0.0}; ///< The aircraft origin.
    glm::dquat render_from_body{1.0, 0.0, 0.0, 0.0};
    glm::dvec3 velocity_m_s{0.0};
};

} // namespace circuit::game

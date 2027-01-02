#include "aircraft/model_pose.h"

#include <algorithm>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace circuit::aircraft {

glm::dmat4 body_from_model(const ModelDefinition& model) {
    // Azimuth is clockwise from -Z seen from above, so undoing it is a positive rotation about +Y.
    const glm::dmat4 turn =
        glm::rotate(glm::dmat4(1.0), glm::radians(model.nose_azimuth_deg), glm::dvec3(0.0, 1.0, 0.0));
    return glm::translate(turn, -model.origin_m);
}

glm::dmat4 surface_rotation(const ControlSurface& surface, const simulation::AircraftState& state) {
    const double angle = state.elevator * surface.elevator_rad + state.aileron * surface.aileron_rad +
                         state.rudder * surface.rudder_rad +
                         state.trailing_edge_flap_rad * surface.trailing_flap +
                         state.leading_edge_flap_rad * surface.leading_flap +
                         state.speed_brake * surface.speed_brake_rad + state.hook * surface.hook_rad;
    const glm::dvec3 axis = glm::normalize(surface.hinge_b - surface.hinge_a);
    const glm::dmat4 to_hinge = glm::translate(glm::dmat4(1.0), surface.hinge_a);
    return glm::translate(glm::rotate(to_hinge, angle, axis), -surface.hinge_a);
}

glm::dmat4 bay_rotation(const BayPart& part, double opened) {
    const glm::dquat turn = glm::slerp(glm::dquat(1.0, 0.0, 0.0, 0.0), part.open, opened);
    return glm::translate(glm::translate(glm::dmat4(1.0), part.pivot) * glm::mat4_cast(turn), -part.pivot);
}

glm::dmat4 gear_rotation(const GearPart& part, const simulation::AircraftState& state) {
    const double share =
        std::clamp((state.gear_extension - part.moves_from) / (part.moves_to - part.moves_from), 0.0, 1.0);
    glm::dquat turn = glm::slerp(part.stowed, glm::dquat(1.0, 0.0, 0.0, 0.0), share);
    if (const auto& axis = part.steer_axis; axis && state.nose_wheel_rad != 0.0) {
        // About an axis that points up a turn to the left is positive.
        turn = turn * glm::angleAxis(-state.nose_wheel_rad, glm::normalize(*axis));
    }
    return glm::translate(glm::translate(glm::dmat4(1.0), part.pivot) * glm::mat4_cast(turn), -part.pivot);
}

} // namespace circuit::aircraft

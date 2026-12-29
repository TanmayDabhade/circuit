#include "aircraft/model_pose.h"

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
                         state.rudder * surface.rudder_rad;
    const glm::dvec3 axis = glm::normalize(surface.hinge_b - surface.hinge_a);
    const glm::dmat4 to_hinge = glm::translate(glm::dmat4(1.0), surface.hinge_a);
    return glm::translate(glm::rotate(to_hinge, angle, axis), -surface.hinge_a);
}

} // namespace circuit::aircraft

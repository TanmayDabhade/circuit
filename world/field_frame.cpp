#include "world/field_frame.h"

namespace circuit::world {

FieldFrame::FieldFrame(const simulation::GeodeticPosition& centre, double heading_rad)
    : level_(centre), heading_rad_(heading_rad),
      // Clockwise from above is the negative sense about +Y.
      level_from_field_(glm::angleAxis(-heading_rad, glm::dvec3(0.0, 1.0, 0.0))) {}

glm::dvec3 FieldFrame::position_to_local(const glm::dvec3& ecef_m) const {
    return glm::conjugate(level_from_field_) * level_.position_to_local(ecef_m);
}

glm::dvec3 FieldFrame::position_to_ecef(const glm::dvec3& field_m) const {
    return level_.position_to_ecef(level_from_field_ * field_m);
}

glm::dvec3 FieldFrame::vector_to_local(const glm::dvec3& ecef) const {
    return glm::conjugate(level_from_field_) * level_.vector_to_local(ecef);
}

glm::dvec3 FieldFrame::vector_to_ecef(const glm::dvec3& field) const {
    return level_.vector_to_ecef(level_from_field_ * field);
}

} // namespace circuit::world

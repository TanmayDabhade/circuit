#pragma once

#include "simulation/geodesy.h"

namespace circuit::world {

/// A tangent frame like simulation::LocalFrame, but turned to a runway: origin at its middle, +X to the right
/// of its heading, +Y up, -Z along it.
class FieldFrame {
public:
    /// `heading_rad` is true, clockwise from north.
    FieldFrame(const simulation::GeodeticPosition& centre, double heading_rad);
    /// For a runway to the north the two are the same.
    FieldFrame(const simulation::LocalFrame& north) : level_(north) {}

    glm::dvec3 position_to_local(const glm::dvec3& ecef_m) const;
    glm::dvec3 position_to_ecef(const glm::dvec3& field_m) const;
    glm::dvec3 vector_to_local(const glm::dvec3& ecef) const;
    glm::dvec3 vector_to_ecef(const glm::dvec3& field) const;

    double heading_rad() const { return heading_rad_; }

private:
    simulation::LocalFrame level_;
    double heading_rad_ = 0.0;
    glm::dquat level_from_field_{1.0, 0.0, 0.0, 0.0};
};

} // namespace circuit::world

#pragma once

#include "simulation/geodesy.h"

#include <glm/mat4x4.hpp>
#include <optional>

namespace circuit::game {

/// The render frame: +X east, +Y up, -Z north at a point at sea level near the aircraft. It moves along, so
/// that "up" and "level" are right wherever the aircraft is. Nothing on the Earth may be kept in render
/// coordinates across a move without carrying it over.
class RenderAnchor {
public:
    /// The sky turns with the frame, by 0.002 degrees at each move: a twentieth of a pixel.
    static constexpr double kMoveAfterM = 200.0;

    explicit RenderAnchor(const glm::dvec3& aircraft_ecef_m);

    const simulation::LocalFrame& frame() const { return frame_; }

    /// Moves the frame if the aircraft has left it behind. Then returns what takes old render coordinates to
    /// new ones.
    std::optional<glm::dmat4> follow(const glm::dvec3& aircraft_ecef_m);

private:
    simulation::LocalFrame frame_;
};

/// Places something whose axes are those of ECEF.
glm::dmat4 render_from_ecef_axes(const simulation::LocalFrame& frame, const glm::dvec3& origin_ecef_m);

} // namespace circuit::game

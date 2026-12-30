#include "game/render_anchor.h"

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace circuit::game {
namespace {

simulation::LocalFrame frame_below(const glm::dvec3& position_ecef_m) {
    simulation::GeodeticPosition foot = simulation::geodetic_from_ecef(position_ecef_m);
    foot.height_m = 0.0;
    return simulation::LocalFrame(foot);
}

} // namespace

RenderAnchor::RenderAnchor(const glm::dvec3& aircraft_ecef_m) : frame_(frame_below(aircraft_ecef_m)) {}

std::optional<glm::dmat4> RenderAnchor::follow(const glm::dvec3& aircraft_ecef_m) {
    const glm::dvec3 local_m = frame_.position_to_local(aircraft_ecef_m);
    if (glm::length(glm::dvec2(local_m.x, local_m.z)) < kMoveAfterM) {
        return std::nullopt;
    }
    const simulation::LocalFrame old = frame_;
    frame_ = frame_below(aircraft_ecef_m);
    return glm::translate(glm::dmat4(1.0), frame_.position_to_local(old.position_to_ecef(glm::dvec3(0.0)))) *
           glm::mat4_cast(frame_.local_from_ecef() * old.ecef_from_local());
}

glm::dmat4 render_from_ecef_axes(const simulation::LocalFrame& frame, const glm::dvec3& origin_ecef_m) {
    return glm::translate(glm::dmat4(1.0), frame.position_to_local(origin_ecef_m)) *
           glm::mat4_cast(frame.local_from_ecef());
}

} // namespace circuit::game

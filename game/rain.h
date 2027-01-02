#pragma once

#include "engine/rendering/effect_mesh.h"
#include "simulation/geodesy.h"

#include <cstddef>
#include <glm/vec3.hpp>
#include <optional>
#include <vector>

namespace circuit::game {

/// The drops around the eye, as streaks along the way they go past it.
class Rain {
public:
    explicit Rain(std::size_t drops);

    /// Once per frame. `elapsed_s` is 0 while the game is paused. `wind_m_s` is local, as in Wind.
    void update(double elapsed_s, const glm::dvec3& eye_ecef_m, const glm::dvec3& wind_m_s);
    /// For shaders/rain.mat, in `frame`. `amount` from 0 to 1 is the share of the drops that is shown, and
    /// none is nearer than `nearest_m`: a cockpit keeps them out.
    rendering::EffectMesh mesh(const simulation::LocalFrame& frame, double amount, double nearest_m) const;

    /// Of the drops past the eye.
    const glm::dvec3& passing_m_s() const { return passing_m_s_; }

private:
    std::vector<glm::dvec3> places_; ///< In a box that repeats in all directions.
    glm::dvec3 moved_m_{0.0};        ///< Within the box, since the beginning, as seen from the eye.
    glm::dvec3 passing_m_s_{0.0};
    std::optional<glm::dvec3> eye_ecef_m_;
};

} // namespace circuit::game

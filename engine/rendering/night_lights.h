#pragma once

#include <glm/vec3.hpp>

namespace circuit::rendering {

/// Sunlight that the moon sends back to us.
struct Moonlight {
    glm::vec3 to_moon{0.0F, 1.0F, 0.0F}; ///< Unit vector in the render frame. May point below the horizon.
    float lux = 0.0F;                    ///< On a surface that faces it, above the air.

    friend bool operator==(const Moonlight&, const Moonlight&) = default;
};

/// A flame that lights what is behind the aircraft, in the render frame.
struct FlameLight {
    glm::dvec3 position_m{0.0};
    glm::vec3 direction{0.0F, 0.0F, 1.0F}; ///< Lights the half of the world on this side.
    float strength = 0.0F;                 ///< 1 for a full afterburner.
};

} // namespace circuit::rendering

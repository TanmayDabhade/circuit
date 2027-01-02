#pragma once

#include "engine/core/result.h"
#include "engine/rendering/effect_mesh.h"

#include <chrono>
#include <filesystem>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace circuit::game {

struct Star {
    glm::dvec3 direction{1.0, 0.0, 0.0}; ///< Unit vector, as world::ecef_from_stars() takes it.
    double magnitude = 0.0;
    double colour = 0.0; ///< B-V: below 0 blue, above 1 orange.
};

/// Reads assets/sky/stars.txt.
core::Result<std::vector<Star>> load_stars(const std::filesystem::path& file);

/// What stands in the sky at one time and place. Unit vectors in the render frame.
struct SkyView {
    glm::dvec3 to_sun{0.0, 1.0, 0.0};
    glm::dvec3 to_moon{0.0, -1.0, 0.0};
    glm::dmat3 render_from_stars{1.0};
};
SkyView sky_view(const glm::dmat3& render_from_ecef, std::chrono::sys_seconds utc);

/// The moon with its phase, and after sunset the stars, for night_sky.mat.
rendering::EffectMesh night_sky_mesh(const std::vector<Star>& stars, const SkyView& view);

} // namespace circuit::game

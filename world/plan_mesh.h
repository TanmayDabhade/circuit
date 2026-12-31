#pragma once

#include "engine/core/mesh_data.h"

#include <glm/vec2.hpp>

namespace circuit::world {

/// Longer pieces would show that the Earth is round: 100 m sag 0.2 mm.
inline constexpr double kLongestPieceM = 100.0;

/// Adds an upward-facing horizontal rectangle, in pieces. UVs are x and z plus `uv_shift`.
void add_rectangle(core::MeshData& mesh, const glm::dvec2& from_xz, const glm::dvec2& to_xz, double y,
                   const glm::dvec2& uv_shift = glm::dvec2(0.0));

} // namespace circuit::world

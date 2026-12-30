#pragma once

#include "engine/core/mesh_data.h"

#include <array>
#include <glm/vec3.hpp>
#include <string_view>

namespace circuit::world {

// Meshes for shaders/painted.mat: one linear colour for each surface, with its glow at night in alpha.

struct Paint {
    double r = 1.0;
    double g = 1.0;
    double b = 1.0;
    double glow = 0.0; ///< 0 to 1: how much of the material's brightest light the surface gives itself.
};

/// A flat surface with its corners counter-clockwise for whoever looks at its front.
void add_face(core::MeshData& mesh, const std::array<glm::dvec3, 4>& corners, const Paint& paint);

/// A box without its bottom. `right`, `up` and `back` are its edges from `corner`, which is the lower left
/// one of the front; they are at right angles and right-handed: right x up points out of the front.
void add_box(core::MeshData& mesh, const glm::dvec3& corner, const glm::dvec3& right, const glm::dvec3& up,
             const glm::dvec3& back, const Paint& paint);

/// Letters of engine/core/stroke_font.h with the lower left corner at `corner`. `right` and `up` have unit
/// length, and the letters face right x up.
void add_text(core::MeshData& mesh, const glm::dvec3& corner, const glm::dvec3& right, const glm::dvec3& up,
              std::string_view text, double capital_m, const Paint& paint);

/// A straight line of paint, `width_m` wide and longer by half of that at both ends.
void add_line(core::MeshData& mesh, const glm::dvec3& from, const glm::dvec3& to, const glm::dvec3& front,
              double width_m, const Paint& paint);

} // namespace circuit::world

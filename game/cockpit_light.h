#pragma once

#include "engine/core/mesh_data.h"

#include <cstddef>
#include <cstdint>
#include <glm/vec3.hpp>
#include <span>
#include <unordered_map>
#include <vector>

namespace circuit::game {

/// Which small cubes of a space something solid passes through. Finds out how much of the sky's light arrives
/// at a point, so that foot wells and corners are as dark as they should be: the renderer's own occlusion
/// sees only what is on the screen, and only nearby.
class SkyLight {
public:
    /// Of the solid parts of these meshes.
    explicit SkyLight(std::span<const core::MeshData* const> meshes);

    /// 0 to 1, for a surface at `place` that faces `normal`.
    double at(const glm::vec3& place, const glm::vec3& normal) const;
    /// Writes it to the y of the texture coordinates, where shaders/cockpit.mat looks for it.
    /// Remembers what it found, because the switches come again at each click.
    void shade(core::MeshData& mesh);

private:
    std::size_t index_of(const glm::ivec3& cell) const;
    bool solid(const glm::vec3& place) const;

    glm::vec3 low_m_{0.0F};
    glm::ivec3 size_{0};
    std::vector<std::uint8_t> cells_;
    std::unordered_map<std::uint64_t, float> known_;
};

/// The same surface with no edge longer than this, so that light can change along it.
core::MeshData divided(const core::MeshData& mesh, float longest_edge_m);

/// Lettering and lines lie flat on their ground and cast no shadow worth drawing. Nor do the walls of
/// the tub, with what is fixed to them: the sun grazes them, and a shadow map would draw stripes.
struct SolidAndFlat {
    core::MeshData solid;
    core::MeshData flat;
};
SolidAndFlat separated(const core::MeshData& mesh);

} // namespace circuit::game

#pragma once

#include <cstdint>
#include <glm/gtc/type_precision.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace circuit::core {

/// Triangles in system memory, ready to hand to the renderer. Counter-clockwise triangles face the viewer.
/// Positions are metres relative to the mesh's own origin, which keeps them within float precision.
struct MeshData {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> uvs; ///< None if the material does not need them.
    /// None, or one for each vertex. What the channels mean is between the mesh and its material.
    std::vector<glm::u8vec4> colors;
    std::vector<std::uint32_t> indices;
};

} // namespace circuit::core

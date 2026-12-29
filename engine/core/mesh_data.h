#pragma once

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace circuit::core {

/// Triangles in system memory, ready to hand to the renderer. Counter-clockwise triangles face the viewer.
/// Positions are metres relative to the mesh's own origin, which keeps them within float precision.
struct MeshData {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> uvs;
    std::vector<std::uint32_t> indices;
};

} // namespace circuit::core

#pragma once

#include <cstdint>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <vector>

namespace circuit::rendering {

/// A corner of something that changes from frame to frame, in the render frame. What the four carry is
/// between the mesh and its material, which reads them as custom0 to custom3.
struct EffectVertex {
    glm::vec3 position_m{0.0F};
    glm::vec4 a{0.0F};
    glm::vec4 b{0.0F};
    glm::vec4 c{0.0F};
    glm::vec4 d{0.0F};
};

struct EffectMesh {
    std::vector<EffectVertex> vertices;
    std::vector<std::uint32_t> indices;
};

} // namespace circuit::rendering

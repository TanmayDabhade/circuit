#include "world/plan_mesh.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace circuit::world {

void add_rectangle(core::MeshData& mesh, const glm::dvec2& from_xz, const glm::dvec2& to_xz, double y,
                   const glm::dvec2& uv_shift) {
    const glm::dvec2 size = to_xz - from_xz;
    const int columns = std::max(1, static_cast<int>(std::ceil(size.x / kLongestPieceM)));
    const int rows = std::max(1, static_cast<int>(std::ceil(size.y / kLongestPieceM)));
    const auto first = static_cast<std::uint32_t>(mesh.positions.size());
    for (int row = 0; row <= rows; ++row) {
        for (int column = 0; column <= columns; ++column) {
            const glm::dvec2 plan = from_xz + size * glm::dvec2(static_cast<double>(column) / columns,
                                                                static_cast<double>(row) / rows);
            mesh.positions.emplace_back(plan.x, y, plan.y);
            mesh.normals.emplace_back(0.0F, 1.0F, 0.0F);
            mesh.uvs.emplace_back(plan + uv_shift);
        }
    }
    const auto index = [&](int column, int row) {
        return first + static_cast<std::uint32_t>(row * (columns + 1) + column);
    };
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            const std::uint32_t north_west = index(column, row);
            const std::uint32_t north_east = index(column + 1, row);
            const std::uint32_t south_west = index(column, row + 1);
            const std::uint32_t south_east = index(column + 1, row + 1);
            mesh.indices.insert(mesh.indices.end(),
                                {south_west, south_east, north_east, south_west, north_east, north_west});
        }
    }
}

} // namespace circuit::world

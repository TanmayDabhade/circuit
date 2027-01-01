#include "world/ship_parts.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <utility>
#include <vector>

namespace circuit::world {

void add_facing(core::MeshData& mesh, std::array<glm::dvec3, 4> corners, const glm::dvec3& out,
                const Paint& paint) {
    const glm::dvec3 twice_area = glm::cross(corners[2] - corners[0], corners[3] - corners[1]);
    if (glm::length(twice_area) < 1e-3) {
        return; // Where the deck is no wider than the hull, nothing lies between the two.
    }
    if (glm::dot(twice_area, out) < 0.0) {
        std::swap(corners[1], corners[3]);
    }
    // Corners may coincide, but not those at the first one, which sets the direction of the surface.
    while (glm::distance(corners[0], corners[1]) < 1e-3 || glm::distance(corners[0], corners[3]) < 1e-3) {
        std::ranges::rotate(corners, corners.begin() + 1);
    }
    add_face(mesh, corners, paint);
}

core::MeshData wake_mesh(const WakeShape& shape) {
    constexpr double kFoamHeightM = 0.15;
    core::MeshData mesh;
    /// A strip in rows from the front to the back; each row has its places and how white the water is there.
    struct Point {
        double x;
        double z;
        double foam;
    };
    const auto strip = [&](const std::vector<std::vector<Point>>& rows) {
        const auto columns = static_cast<std::uint32_t>(rows.front().size());
        const auto first = static_cast<std::uint32_t>(mesh.positions.size());
        for (const auto& row : rows) {
            for (const Point& point : row) {
                mesh.positions.emplace_back(point.x, kFoamHeightM, point.z);
                mesh.normals.emplace_back(0.0F, 1.0F, 0.0F);
                mesh.colors.emplace_back(255, 255, 255,
                                         static_cast<std::uint8_t>(std::lround(255.0 * point.foam)));
            }
        }
        for (std::uint32_t row = 0; row + 1 < rows.size(); ++row) {
            for (std::uint32_t column = 0; column + 1 < columns; ++column) {
                const std::uint32_t a = first + row * columns + column;
                // Columns run to starboard and rows aft.
                for (const std::uint32_t index :
                     {a, a + columns, a + 1, a + 1, a + columns, a + columns + 1}) {
                    mesh.indices.push_back(index);
                }
            }
        }
    };
    const double stern_z = shape.length_m / 2.0 - shape.stern_m;
    std::vector<std::vector<Point>> rows;
    for (int i = 0; i <= 40; ++i) {
        const double share = i / 40.0;
        const double behind = shape.reach_m * share * share;
        const double half = shape.width_m + 0.045 * behind;
        const double foam = 0.85 * std::exp(-behind / shape.fade_m) * (1.0 - share);
        rows.push_back({{-half, stern_z + behind, 0.0},
                        {-0.7 * half, stern_z + behind, 0.8 * foam},
                        {0.0, stern_z + behind, foam},
                        {0.7 * half, stern_z + behind, 0.8 * foam},
                        {half, stern_z + behind, 0.0}});
    }
    strip(rows);
    // What the bow throws aside, along the hull and on past the stern.
    for (const double side : {-1.0, 1.0}) {
        rows.clear();
        for (int i = 0; i <= 40; ++i) {
            const double from_bow = shape.bow_wave_from + shape.bow_wave_m * i / 40.0;
            const double y = shape.length_m - from_bow;
            const double hull = shape.half_beam_m(std::max(y, shape.stern_m));
            const double wide = 1.5 + 0.055 * from_bow;
            const double foam = 0.95 * std::exp(-from_bow / shape.fade_m) * (1.0 - i / 40.0);
            const double z = shape.length_m / 2.0 - y;
            std::vector<Point> row{{side * (hull - 1.0), z, foam},
                                   {side * (hull + 0.5 * wide), z, 0.8 * foam},
                                   {side * (hull + wide), z, 0.0}};
            if (side < 0.0) {
                std::ranges::reverse(row);
            }
            rows.push_back(std::move(row));
        }
        strip(rows);
    }
    return mesh;
}

} // namespace circuit::world

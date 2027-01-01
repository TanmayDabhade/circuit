// After theater/mesh.rs of the Rust simulator; docs/reference/WORLD_GENERATION.md, "Tiles".
#include "world/terrain_tiles.h"

#include "world/scenery.h"

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec4.hpp>
#include <numbers>
#include <utility>

namespace circuit::world {
namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kSplitDistance = 1.5; ///< In tile widths.
constexpr double kMergeDistance = 1.5 * 1.15;

struct Corner {
    double latitude_rad;
    double longitude_rad;
};

/// Whole numbers over the entire level, times a step that halves from level to level: a corner of several
/// tiles gets the same bits from each.
Corner corner_of(const TileKey& key, int column, int row) {
    const std::int64_t rows = std::int64_t{kTileCells} << key.level;
    const std::int64_t columns = 2 * rows;
    const std::int64_t i =
        (std::int64_t{key.column} * kTileCells + column + columns) % columns; // 180 E is 180 W.
    const std::int64_t j = std::clamp<std::int64_t>(std::int64_t{key.row} * kTileCells + row, 0, rows);
    const double step = kPi / static_cast<double>(rows);
    return {kPi / 2.0 - static_cast<double>(j) * step, static_cast<double>(i) * step - kPi};
}

glm::dvec3 up_at(const Corner& corner) {
    return {std::cos(corner.latitude_rad) * std::cos(corner.longitude_rad),
            std::cos(corner.latitude_rad) * std::sin(corner.longitude_rad), std::sin(corner.latitude_rad)};
}

double width_m(const TileKey& key) {
    return key.size_rad() * simulation::kEarthEquatorialRadiusM;
}

/// The largest rectangle of the map the tile covers, west and north first.
std::pair<MapPositionKm, MapPositionKm> map_bounds(const TileKey& key) {
    const Corner north_west = corner_of(key, 0, 0);
    // From the size, because the eastern edge of the last column would come out as 180 W.
    const MapPositionKm from =
        map_from_geodetic({north_west.latitude_rad, north_west.longitude_rad + key.size_rad() / 2.0, 0.0});
    const double degrees = glm::degrees(key.size_rad());
    const double half_width_km = degrees / 2.0 * 111.31949;
    return {{from.x - half_width_km, from.y}, {from.x + half_width_km, from.y + degrees * 110.57428}};
}

struct Vertex {
    glm::dvec3 position_ecef_m;
    glm::u8vec4 cover; ///< See build_tile().
};

Vertex vertex_at(const TerrainFunction& terrain, const TileKey& key, int column, int row) {
    const Corner corner = corner_of(key, column, row);
    const MapPositionKm place = map_from_geodetic({corner.latitude_rad, corner.longitude_rad, 0.0});
    const TerrainSample ground = terrain.at(place);

    // Higher in the south, as in the reference simulator, which puts the line at 1000 + 1.3 y m.
    const double above_snow_line_m = ground.height_m - (1000.0 + 1.3 * place.y);
    const double snow = glm::smoothstep(-100.0, 150.0, above_snow_line_m);
    // Beaches: the ground rises to 2.5 m at the shore, whatever lies behind.
    const double sand = std::max(ground.desert, 1.0 - glm::smoothstep(1.2, 3.0, ground.height_m));
    const glm::dvec4 cover(ground.forest, sand, snow, ground.water ? 1.0 : 0.0);
    return {simulation::ecef_from_geodetic({corner.latitude_rad, corner.longitude_rad, ground.height_m}),
            glm::u8vec4(glm::round(glm::clamp(cover, 0.0, 1.0) * 255.0))};
}

} // namespace

double tile_distance_m(const TileKey& key, const simulation::GeodeticPosition& camera,
                       const glm::dvec3& camera_ecef_m) {
    const Corner north_west = corner_of(key, 0, 0);
    const double half = key.size_rad() / 2.0;
    const double middle = north_west.longitude_rad + half;
    const double east = std::remainder(camera.longitude_rad - middle, 2.0 * kPi);
    const simulation::GeodeticPosition nearest{
        std::clamp(camera.latitude_rad, north_west.latitude_rad - 2.0 * half, north_west.latitude_rad),
        middle + std::clamp(east, -half, half), std::clamp(camera.height_m, 0.0, kHighestGroundM)};
    return glm::distance(simulation::ecef_from_geodetic(nearest), camera_ecef_m);
}

std::array<TileKey, 4> TileKey::children() const {
    const int c = 2 * column;
    const int r = 2 * row;
    return {{{level + 1, c, r}, {level + 1, c + 1, r}, {level + 1, c, r + 1}, {level + 1, c + 1, r + 1}}};
}

double TileKey::size_rad() const {
    return std::ldexp(kPi, -level);
}

glm::dvec3 tile_vertex(const TerrainFunction& terrain, const TileKey& key, int column, int row) {
    return vertex_at(terrain, key, column, row).position_ecef_m;
}

TerrainTile build_tile(const TerrainFunction& terrain, const TileKey& key) {
    constexpr int kSide = kTileCells + 1;
    constexpr int kWide = kSide + 2; // One more vertex all round, so normals match those of the neighbours.
    std::vector<Vertex> ground;
    ground.reserve(std::size_t{kWide} * kWide);
    for (int row = -1; row <= kSide; ++row) {
        for (int column = -1; column <= kSide; ++column) {
            ground.push_back(vertex_at(terrain, key, column, row));
        }
    }
    const auto vertex = [&ground](int column, int row) -> const Vertex& {
        return ground[static_cast<std::size_t>(row + 1) * kWide + static_cast<std::size_t>(column + 1)];
    };
    const auto at = [&vertex](int column, int row) -> const glm::dvec3& {
        return vertex(column, row).position_ecef_m;
    };

    TerrainTile tile;
    tile.centre_ecef_m = at(kTileCells / 2, kTileCells / 2);
    core::MeshData& mesh = tile.mesh;

    constexpr double kUvPeriodM = 4096.0;
    const double cell_deg = glm::degrees(key.size_rad()) / kTileCells;
    const glm::dvec2 cell_m(cell_deg * 111'319.49, cell_deg * 110'574.28);
    const glm::dvec2 uv_start(std::fmod(static_cast<double>(key.column) * kTileCells * cell_m.x, kUvPeriodM),
                              std::fmod(static_cast<double>(key.row) * kTileCells * cell_m.y, kUvPeriodM));

    for (int row = 0; row < kSide; ++row) {
        for (int column = 0; column < kSide; ++column) {
            const glm::dvec3 east = at(column + 1, row) - at(column - 1, row);
            const glm::dvec3 north = at(column, row - 1) - at(column, row + 1);
            const glm::dvec3 across = glm::cross(east, north);
            const double area = glm::length(across);
            // All columns meet at a pole, where there is no east.
            const glm::dvec3 normal = area > 1e-6 ? across / area : up_at(corner_of(key, column, row));
            mesh.positions.emplace_back(at(column, row) - tile.centre_ecef_m);
            mesh.normals.emplace_back(normal);
            mesh.uvs.emplace_back(uv_start + glm::dvec2(column, row) * cell_m);
            mesh.colors.push_back(vertex(column, row).cover);
        }
    }
    const auto index = [](int column, int row) { return static_cast<std::uint32_t>(row * kSide + column); };
    for (int row = 0; row < kTileCells; ++row) {
        for (int column = 0; column < kTileCells; ++column) {
            const std::uint32_t nw = index(column, row);
            const std::uint32_t ne = index(column + 1, row);
            const std::uint32_t sw = index(column, row + 1);
            const std::uint32_t se = index(column + 1, row + 1);
            mesh.indices.insert(mesh.indices.end(), {nw, sw, ne, ne, sw, se});
        }
    }

    const double skirt_m = std::clamp(0.02 * width_m(key), 8.0, 50'000.0);
    // Each edge with the tile on its left, seen from above, so the skirt faces outwards.
    const std::array<std::array<glm::ivec2, 2>, 4> edges{{{{{0, 0}, {0, 1}}},
                                                          {{{0, kTileCells}, {1, 0}}},
                                                          {{{kTileCells, kTileCells}, {0, -1}}},
                                                          {{{kTileCells, 0}, {-1, 0}}}}};
    for (const auto& [start, along] : edges) {
        const auto first = static_cast<std::uint32_t>(mesh.positions.size());
        for (int k = 0; k < kSide; ++k) {
            const glm::ivec2 corner = start + along * k;
            const std::uint32_t top = index(corner.x, corner.y);
            const glm::dvec3 down = up_at(corner_of(key, corner.x, corner.y)) * -skirt_m;
            mesh.positions.emplace_back(at(corner.x, corner.y) + down - tile.centre_ecef_m);
            mesh.normals.push_back(
                glm::vec3(mesh.normals[top])); // Copies: the vectors may move as they grow.
            mesh.uvs.push_back(glm::vec2(mesh.uvs[top]));
            mesh.colors.push_back(vertex(corner.x, corner.y).cover);
            if (k > 0) {
                const auto hanging = first + static_cast<std::uint32_t>(k);
                const std::uint32_t before = index(corner.x - along.x, corner.y - along.y);
                mesh.indices.insert(mesh.indices.end(),
                                    {before, hanging - 1, top, top, hanging - 1, hanging});
            }
        }
    }
    if (key.level >= kCoarsestSceneryLevel) {
        const glm::dvec3 up = up_at(corner_of(key, kTileCells / 2, kTileCells / 2));
        tile.scenery = build_scenery(
            terrain, {&mesh, kTileCells, key.level,
                      glm::dvec2(key.column, key.row) * (static_cast<double>(kTileCells) * cell_m), cell_m,
                      glm::normalize(glm::cross(glm::dvec3(0.0, 0.0, 1.0), up)), up});
    }
    return tile;
}

void TileSelection::update(const simulation::GeodeticPosition& camera) {
    tiles_.clear();
    std::set<TileKey> split;
    const glm::dvec3 camera_ecef_m = simulation::ecef_from_geodetic(camera);
    visit({0, 0, 0}, camera, camera_ecef_m, split);
    visit({0, 1, 0}, camera, camera_ecef_m, split);
    split_ = std::move(split);
}

void TileSelection::visit(const TileKey& key, const simulation::GeodeticPosition& camera,
                          const glm::dvec3& camera_ecef_m, std::set<TileKey>& split) {
    const double limit = split_.contains(key) ? kMergeDistance : kSplitDistance;
    bool divide =
        key.level < kFinestTileLevel && tile_distance_m(key, camera, camera_ecef_m) < limit * width_m(key);
    if (divide && key.level >= kFinestSeaLevel) {
        const auto [north_west, south_east] = map_bounds(key);
        divide = !terrain_->open_sea(north_west, south_east);
    }
    if (!divide) {
        tiles_.push_back(key);
        return;
    }
    split.insert(key);
    for (const TileKey& child : key.children()) {
        visit(child, camera, camera_ecef_m, split);
    }
}

} // namespace circuit::world

#include "world/terrain_tiles.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>
#include <vector>

using namespace circuit;
using world::kTileCells;
using world::TileKey;

namespace {

constexpr std::size_t kGridVertices = (kTileCells + 1) * (kTileCells + 1);

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction loaded =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    return loaded;
}

/// The tile of `level` over a place on the map.
TileKey tile_over(const world::MapPositionKm& place, int level) {
    const auto position = world::geodetic_from_map(place, 0.0);
    const double size = std::numbers::pi / std::exp2(level);
    const double east = std::remainder(position.longitude_rad, 2.0 * std::numbers::pi) + std::numbers::pi;
    return {level, static_cast<int>(east / size),
            static_cast<int>((std::numbers::pi / 2.0 - position.latitude_rad) / size)};
}

std::vector<TileKey> sorted(std::span<const TileKey> tiles) {
    std::vector<TileKey> keys(tiles.begin(), tiles.end());
    std::ranges::sort(keys);
    return keys;
}

constexpr world::MapPositionKm kHills{60.0, 420.0};

} // namespace

TEST_CASE("Neighbouring tiles share their edges exactly", "[world][terrain]") {
    const TileKey west = tile_over(kHills, 14);
    const TileKey east{west.level, west.column + 1, west.row};
    const TileKey south{west.level, west.column, west.row + 1};
    const auto west_tile = world::build_tile(terrain(), west);
    const auto east_tile = world::build_tile(terrain(), east);
    const auto south_tile = world::build_tile(terrain(), south);
    const auto placed = [](const world::TerrainTile& tile, int column, int row) {
        const auto i = static_cast<std::size_t>(row * (kTileCells + 1) + column);
        return std::pair(tile.centre_ecef_m + glm::dvec3(tile.mesh.positions[i]), tile.mesh.normals[i]);
    };
    for (int k = 0; k <= kTileCells; ++k) {
        CAPTURE(k);
        CHECK(world::tile_vertex(terrain(), west, kTileCells, k) ==
              world::tile_vertex(terrain(), east, 0, k));
        CHECK(world::tile_vertex(terrain(), west, k, kTileCells) ==
              world::tile_vertex(terrain(), south, k, 0));
        // Offsets below 1,024 m are 32-bit with steps of 0.06 mm.
        const auto [a, a_normal] = placed(west_tile, kTileCells, k);
        const auto [b, b_normal] = placed(east_tile, 0, k);
        const auto [c, c_normal] = placed(west_tile, k, kTileCells);
        const auto [d, d_normal] = placed(south_tile, k, 0);
        CHECK(glm::distance(a, b) < 2e-4);
        CHECK(glm::distance(c, d) < 2e-4);
        CHECK(a_normal == b_normal);
        CHECK(c_normal == d_normal);
    }
    // Every second vertex of a child is a vertex of its parent.
    const TileKey parent{west.level - 1, west.column / 2, west.row / 2};
    const TileKey child = parent.children()[3];
    CHECK(world::tile_vertex(terrain(), child, 10, 20) == world::tile_vertex(terrain(), parent, 37, 42));
}

TEST_CASE("Tiles meet at the date line and close at the poles", "[world][terrain]") {
    CHECK(world::tile_vertex(terrain(), {5, 63, 9}, kTileCells, 7) ==
          world::tile_vertex(terrain(), {5, 0, 9}, 0, 7));
    const auto polar = world::build_tile(terrain(), {3, 4, 0});
    for (const glm::vec3& normal : polar.mesh.normals) {
        REQUIRE(std::abs(glm::length(normal) - 1.0F) < 1e-5F);
    }
    CHECK(polar.mesh.normals.front().z > 0.999F);
}

TEST_CASE("A tile is a closed sheet that faces up, with a skirt facing out", "[world][terrain]") {
    const auto tile = world::build_tile(terrain(), tile_over(kHills, 14));
    const core::MeshData& mesh = tile.mesh;
    CHECK(mesh.positions.size() == kGridVertices + 4 * (kTileCells + 1));
    CHECK(mesh.normals.size() == mesh.positions.size());
    CHECK(mesh.uvs.size() == mesh.positions.size());
    CHECK(mesh.indices.size() == 6 * (kTileCells * kTileCells + 4 * kTileCells));
    const glm::vec3 up(glm::normalize(tile.centre_ecef_m));
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        REQUIRE(std::max({mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2]}) <
                mesh.positions.size());
        const glm::vec3 a = mesh.positions[mesh.indices[i]];
        const glm::vec3 b = mesh.positions[mesh.indices[i + 1]];
        const glm::vec3 c = mesh.positions[mesh.indices[i + 2]];
        const glm::vec3 facing = glm::cross(b - a, c - a);
        if (i < std::size_t{6} * kTileCells * kTileCells) {
            REQUIRE(glm::dot(facing, up) > 0.0F);
        } else {
            const glm::vec3 outward = a - up * glm::dot(a, up);
            REQUIRE(glm::dot(facing, outward) > 0.0F);
        }
    }
    for (std::size_t i = 0; i < kGridVertices; ++i) {
        REQUIRE(glm::dot(mesh.normals[i], up) > 0.0F);
    }
    // 2% of 1,223 m.
    CHECK(std::abs(glm::distance(mesh.positions[0], mesh.positions[kGridVertices]) - 24.5F) < 0.1F);
}

TEST_CASE("Texture coordinates continue from tile to tile", "[world][terrain]") {
    const TileKey west = tile_over(kHills, 14);
    const auto a = world::build_tile(terrain(), west);
    const auto b = world::build_tile(terrain(), {west.level, west.column + 1, west.row});
    const float step = a.mesh.uvs[kTileCells].x - b.mesh.uvs[0].x;
    // Whole periods apart, to the 0.5 mm steps of a 32-bit number near 5,000, twice.
    CHECK(std::abs(std::remainder(step, 4096.0F)) < 2e-3F);
}

TEST_CASE("Selected tiles cover the Earth once and are finest under the camera", "[world][terrain]") {
    for (const world::MapPositionKm place : {kHills, world::MapPositionKm(512.0, 448.0), {250.0, 440.0}}) {
        for (const double height_m : {3.0, 2'600.0, 12'000.0, 400'000.0}) {
            CAPTURE(place.x, place.y, height_m);
            world::TileSelection selection(terrain());
            selection.update(world::geodetic_from_map(place, height_m));
            double area =
                0.0; // A root tile is 1; every level has quarters of the one before. Exact in binary.
            for (const TileKey& key : selection.tiles()) {
                area += std::exp2(-2 * key.level);
            }
            CHECK(area == 2.0);
            CHECK(selection.tiles().size() < 900); // As many as the old simulator kept.
        }
    }
    const auto finest_level = [](const world::MapPositionKm& place, double height_m) {
        world::TileSelection selection(terrain());
        selection.update(world::geodetic_from_map(place, height_m));
        return std::ranges::max(selection.tiles(), {}, &TileKey::level).level;
    };
    CHECK(finest_level(kHills, 3.0) == world::kFinestTileLevel);
    // More than 100 km from any land on the map.
    CHECK(finest_level({536.0, 600.0}, 3.0) == world::kFinestSeaLevel);
    CHECK(finest_level(kHills, 100'000.0) < 10);
}

TEST_CASE("Circling does not make tiles come and go", "[world][terrain]") {
    // Tiles split at 1.5 widths and merge at 1.725. The finest that can split are 2.4 km wide, so a circle
    // 500 m across never spans the 550 m between.
    world::TileSelection selection(terrain());
    const auto lap = [&selection](auto&& each) {
        for (int k = 0; k < 360; ++k) {
            const double angle = glm::radians(static_cast<double>(k));
            selection.update(world::geodetic_from_map(
                kHills + 0.25 * glm::dvec2(std::cos(angle), std::sin(angle)), 1'500.0));
            each(sorted(selection.tiles()));
        }
    };
    lap([](const auto&) {});
    const std::vector<TileKey> settled = sorted(selection.tiles());
    int changes = 0;
    lap([&](const std::vector<TileKey>& tiles) { changes += tiles != settled ? 1 : 0; });
    CHECK(changes == 0);
}

TEST_CASE("What counts as open sea has no land", "[world][terrain]") {
    int sea = 0;
    int land = 0;
    for (double x = 0.0; x < 1024.0; x += 32.0) {
        for (double y = 0.0; y < 896.0; y += 32.0) {
            if (!terrain().open_sea({x, y}, {x + 32.0, y + 32.0})) {
                ++land;
                continue;
            }
            ++sea;
            for (double dx = 0.0; dx <= 32.0; dx += 4.0) {
                for (double dy = 0.0; dy <= 32.0; dy += 4.0) {
                    REQUIRE(terrain().at({x + dx, y + dy}).water);
                }
            }
        }
    }
    CHECK(sea > 100);
    CHECK(land > 100);
    CHECK(terrain().open_sea({5'000.0, 0.0}, {6'000.0, 800.0}));
}

TEST_CASE("Tiles say what covers the ground", "[world][terrain]") {
    // The tile of the finest level around a place on the map, and the cover of its nearest vertex.
    const auto cover_at = [](double x_km, double y_km) {
        const auto place = world::geodetic_from_map({x_km, y_km}, 0.0);
        const double size = world::TileKey{world::kFinestTileLevel, 0, 0}.size_rad();
        const double column = (place.longitude_rad + std::numbers::pi) / size;
        const double row = (std::numbers::pi / 2.0 - place.latitude_rad) / size;
        const world::TileKey key{world::kFinestTileLevel, static_cast<int>(column), static_cast<int>(row)};
        const auto tile = world::build_tile(terrain(), key);
        REQUIRE(tile.mesh.colors.size() == tile.mesh.positions.size());
        const auto across = std::lround((column - std::floor(column)) * world::kTileCells);
        const auto down = std::lround((row - std::floor(row)) * world::kTileCells);
        return tile.mesh.colors[static_cast<std::size_t>(down * (world::kTileCells + 1) + across)];
    };
    // Halden's runway: 45 m up, inland, and a little forest in the map's cell, 0.15 of 255.
    const glm::u8vec4 runway = cover_at(440.0, 414.0);
    CHECK(int{runway.r} == std::lround(255.0 * terrain().at({440.0, 414.0}).forest));
    CHECK((runway.g == 0 && runway.b == 0 && runway.a == 0));
    // Water, snow and forest where the function of the terrain has them.
    int sea = 0;
    int snow = 0;
    int forest = 0;
    for (double x_km = 100.0; x_km < 900.0; x_km += 40.0) {
        for (double y_km = 100.0; y_km < 700.0; y_km += 40.0) {
            const auto ground = terrain().at({x_km, y_km});
            const glm::u8vec4 cover = cover_at(x_km, y_km);
            CAPTURE(x_km, y_km, ground.height_m);
            if (ground.water) {
                ++sea;
                CHECK(cover.a > 0);
            } else if (ground.height_m > 1000.0 + 1.3 * y_km + 250.0) {
                ++snow;
                CHECK(cover.b > 200);
            } else if (ground.forest > 0.9) {
                ++forest;
                CHECK(cover.r > 225); // Changes over kilometres, and the vertex is within 14 m.
            }
        }
    }
    CHECK(sea > 0);
    CHECK(snow > 0);
    CHECK(forest > 0);
}

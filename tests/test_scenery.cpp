#include "world/airport_layout.h"
#include "world/scenery.h"
#include "world/terrain_tiles.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <numbers>
#include <set>
#include <tuple>
#include <vector>

using namespace circuit;
using world::TileKey;

namespace {

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction loaded =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    return loaded;
}

TileKey tile_over(const world::MapPositionKm& place, int level) {
    const auto position = world::geodetic_from_map(place, 0.0);
    const double size = std::numbers::pi / std::exp2(level);
    return {level, static_cast<int>((position.longitude_rad + std::numbers::pi) / size),
            static_cast<int>((std::numbers::pi / 2.0 - position.latitude_rad) / size)};
}

world::MapPositionKm map_place(const glm::dvec3& ecef_m) {
    return world::map_from_geodetic(simulation::geodetic_from_ecef(ecef_m));
}

/// As the texture coordinates of the terrain count: metres east of 180 W and south of the pole.
glm::dvec2 ground_place(const world::MapPositionKm& place) {
    // The map's middle is 30 degrees east of 180 W and on the equator. Kilometres in a degree are those of
    // world/terrain_function.
    const auto position = world::geodetic_from_map(place, 0.0);
    const auto east = world::geodetic_from_map(place + glm::dvec2(1.0, 0.0), 0.0);
    const auto south = world::geodetic_from_map(place + glm::dvec2(0.0, 1.0), 0.0);
    return {(position.longitude_rad + std::numbers::pi) / (east.longitude_rad - position.longitude_rad) *
                1000.0,
            (std::numbers::pi / 2.0 - position.latitude_rad) / (position.latitude_rad - south.latitude_rad) *
                1000.0};
}

/// Farmland with woods around an airport.
const world::MapPositionKm& country() {
    return terrain().airfields().front().centre_km;
}

} // namespace

TEST_CASE("Scenery is a mesh whose faces look outwards, the same each time", "[world][scenery]") {
    const TileKey key = tile_over(country() + glm::dvec2(3.0, 3.0), 14);
    const core::MeshData mesh = world::build_tile(terrain(), key).scenery;
    REQUIRE(mesh.indices.size() > 3000);
    CHECK(mesh.normals.size() == mesh.positions.size());
    CHECK(mesh.colors.size() == mesh.positions.size());
    CHECK(mesh.uvs.empty());
    REQUIRE(std::ranges::max(mesh.indices) < mesh.positions.size());
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        const auto [a, b, c] = std::tuple(mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2]);
        const glm::vec3 facing =
            glm::cross(mesh.positions[b] - mesh.positions[a], mesh.positions[c] - mesh.positions[a]);
        REQUIRE(glm::dot(facing, mesh.normals[a] + mesh.normals[b] + mesh.normals[c]) > 0.0F);
    }
    const core::MeshData again = world::build_tile(terrain(), key).scenery;
    CHECK(again.positions == mesh.positions);
    CHECK(again.indices == mesh.indices);
    CHECK(world::build_tile(terrain(), tile_over(country(), world::kCoarsestSceneryLevel - 1))
              .scenery.indices.empty());
}

TEST_CASE("Hedges of neighbouring places add up to those of both", "[world][scenery]") {
    const glm::dvec2 corner(9'000'123.0, 7'000'456.0);
    const auto count = [](const glm::dvec2& from, const glm::dvec2& to) {
        return world::hedges(from, to).size();
    };
    const std::size_t all = count(corner, corner + 1400.0);
    CHECK(all > 100);
    CHECK(count(corner, corner + glm::dvec2(700.0, 1400.0)) +
              count(corner + glm::dvec2(700.0, 0.0), corner + 1400.0) ==
          all);
}

TEST_CASE("Neighbouring tiles do not show a thing twice", "[world][scenery]") {
    const TileKey key = tile_over(country() + glm::dvec2(3.0, 3.0), 14);
    std::set<std::tuple<std::int64_t, std::int64_t, std::int64_t>> seen;
    for (const auto& [column, row] : {std::pair(0, 0), std::pair(1, 0), std::pair(0, 1), std::pair(1, 1)}) {
        const auto tile = world::build_tile(terrain(), {key.level, key.column + column, key.row + row});
        decltype(seen) here;
        for (const glm::vec3& position : tile.scenery.positions) {
            // In steps of 5 cm; offsets within a tile are exact to 0.06 mm.
            const glm::dvec3 at = glm::round((tile.centre_ecef_m + glm::dvec3(position)) * 20.0);
            here.emplace(static_cast<std::int64_t>(at.x), static_cast<std::int64_t>(at.y),
                         static_cast<std::int64_t>(at.z));
        }
        std::size_t twice = 0;
        for (const auto& place : here) {
            twice += seen.contains(place) ? 1 : 0;
        }
        CHECK(twice == 0);
        seen.merge(here);
    }
}

TEST_CASE("Nothing stands on a road, in water or at an airport", "[world][scenery]") {
    for (const world::Airfield& airfield : terrain().airfields()) {
        CAPTURE(airfield.ident);
        for (const double along_m : {-0.5, 0.5}) {
            const auto tile = world::build_tile(
                terrain(),
                tile_over(world::map_from_field(airfield, {100.0, along_m * airfield.length_m}), 14));
            std::size_t on_road = 0;
            std::size_t at_airport = 0;
            std::size_t in_water = 0;
            for (const glm::vec3& position : tile.scenery.positions) {
                const world::MapPositionKm place = map_place(tile.centre_ecef_m + glm::dvec3(position));
                const world::FieldPositionM field = glm::abs(world::field_from_map(airfield, place));
                // Lights end 930 m before the runway, hangars 405 m beside it.
                at_airport += (field.x < 420.0 && field.y < airfield.length_m / 2.0) ||
                                      (field.x < 60.0 && field.y < airfield.length_m / 2.0 + 930.0)
                                  ? 1
                                  : 0;
                // The pavement is 3 m to each side.
                on_road += world::ground_pattern(ground_place(place)).road_m < 3.5 ? 1 : 0;
                in_water += terrain().at(place).water ? 1 : 0;
            }
            CHECK(at_airport == 0);
            CHECK(on_road == 0);
            // A crown may hang over the shore, which the tile knows to 19 m.
            CHECK(in_water * 50 <= tile.scenery.positions.size());
        }
    }
}

TEST_CASE("There are woods and villages, and no tile costs too much", "[world][scenery]") {
    std::size_t most = 0;
    std::size_t lit = 0;
    std::size_t total = 0;
    for (int east = 0; east < 5; ++east) {
        for (int south = 0; south < 5; ++south) {
            const auto place = country() + glm::dvec2(east - 2, south - 2) * 2.4;
            const core::MeshData mesh = world::build_tile(terrain(), tile_over(place, 13)).scenery;
            most = std::max(most, mesh.indices.size() / 3);
            total += mesh.indices.size() / 3;
            lit += static_cast<std::size_t>(std::ranges::count_if(
                mesh.colors, [](const glm::u8vec4& color) { return color.a > 0 && color.a < 255; }));
        }
    }
    INFO("Most " << most << ", together " << total << " triangles, " << lit / 4 << " lit windows");
    CHECK(total > 50'000);
    CHECK(lit > 400);
    // A full wood has (2,400 m / 32 m)^2 trees of four triangles.
    CHECK(most < 30'000);
}

TEST_CASE("Small hills rise between the airports and not on them", "[world][terrain]") {
    for (const world::Airfield& airfield : terrain().airfields()) {
        CHECK(std::abs(terrain().at(airfield.centre_km).hills_m) < 1e-9);
    }
    double highest = 0.0;
    double lowest = 1e9;
    for (int i = 0; i < 400; ++i) {
        const double hill = terrain().at(country() + glm::dvec2(i % 20, i / 20) * 0.7 + 6.0).hills_m;
        highest = std::max(highest, hill);
        lowest = std::min(lowest, hill);
    }
    CHECK(highest > 25.0);
    CHECK(highest <= world::kHillsM);
    CHECK(lowest >= -1e-9);
}

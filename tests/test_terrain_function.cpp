#include "world/terrain_function.h"

#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <sstream>
#include <string>

using namespace circuit;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;

namespace {

const std::filesystem::path kSource = CIRCUIT_SOURCE_DIR;

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction loaded =
        world::TerrainFunction::load(kSource / "assets/world").value();
    return loaded;
}

std::string text_of(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    REQUIRE(file);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

/// `along` the runway heading and `right` of it, in metres.
world::MapPositionKm beside(const world::Airfield& field, double along, double right) {
    const double s = std::sin(field.heading_rad);
    const double c = std::cos(field.heading_rad);
    return field.centre_km + glm::dvec2(s * along + c * right, -c * along + s * right) / 1000.0;
}

} // namespace

TEST_CASE("The port gives the 1,000 reference heights", "[world][terrain]") {
    // Derived by tools/reference/world_port.py, a separate port of the same source. Backlog T2 allows 1 cm.
    std::istringstream file(text_of(kSource / "docs/reference/data/world_heights.csv"));
    std::string line;
    std::getline(file, line);
    int rows = 0;
    int water = 0;
    double worst_m = 0.0;
    while (std::getline(file, line)) {
        std::istringstream row(line);
        double x = 0.0;
        double y = 0.0;
        double height_m = 0.0;
        int is_water = 0;
        char comma = 0;
        REQUIRE(row >> x >> comma >> y >> comma >> height_m >> comma >> is_water);
        const world::TerrainSample sample = terrain().at({x, y});
        CAPTURE(x, y);
        CHECK(sample.water == (is_water == 1));
        worst_m = std::max(worst_m, std::abs(sample.height_m - sample.hills_m - height_m));
        ++rows;
        water += is_water;
    }
    CHECK(rows == 1000);
    CHECK(water > 100);
    CHECK(water < 900);
    CHECK(worst_m < 0.01);
}

TEST_CASE("Every airfield is level and has clear approaches", "[world][terrain]") {
    REQUIRE(terrain().airfields().size() == 22);
    for (const world::Airfield& field : terrain().airfields()) {
        CAPTURE(field.ident);
        for (const double along : {-1500.0, 0.0, 1500.0}) {
            for (const double right : {-450.0, 0.0, 450.0}) {
                const auto ground = terrain().at(beside(field, along, right));
                CHECK_FALSE(ground.water);
                CHECK_THAT(ground.height_m, WithinAbs(field.elevation_m, 0.01));
            }
        }
        for (const double way : {-1.0, 1.0}) {
            for (double out_m = 2000.0; out_m < 16'000.0; out_m += 500.0) {
                const auto ground = terrain().at(beside(field, way * (field.length_m / 2.0 + out_m), 0.0));
                const double glide_path_m = field.elevation_m + out_m * std::tan(glm::radians(3.0));
                CHECK(glide_path_m - ground.height_m > 40.0);
            }
        }
    }
}

TEST_CASE("The world ends in open sea, however far away", "[world][terrain]") {
    for (const world::MapPositionKm place : {world::MapPositionKm(-200.0, 400.0),
                                             {1300.0, 400.0},
                                             {500.0, -300.0},
                                             {500.0, 1200.0},
                                             {-19'000.0, 9'000.0}}) {
        CAPTURE(place.x, place.y);
        CHECK(terrain().at(place).water);
        CHECK(terrain().at(place).height_m == 0.0);
    }
}

TEST_CASE("Map places and geodetic positions agree", "[world][terrain]") {
    const auto centre = world::map_from_geodetic({0.0, glm::radians(-150.0), 0.0});
    CHECK(glm::length(centre - world::kMapSizeKm / 2.0) < 1e-9);
    // One degree north is up the map, so a smaller y.
    CHECK_THAT(world::map_from_geodetic({glm::radians(1.0), glm::radians(-150.0), 0.0}).y,
               WithinAbs(448.0 - 110.57428, 1e-9));
    const world::MapPositionKm place(123.4, 777.7);
    const auto position = world::geodetic_from_map(place, 12.0);
    CHECK(position.height_m == 12.0);
    CHECK(glm::length(world::map_from_geodetic(position) - place) < 1e-9);
    // 179 E is 31 degrees west of the centre, across the date line.
    CHECK_THAT(world::map_from_geodetic({0.0, glm::radians(179.0), 0.0}).x,
               WithinAbs(512.0 - 31.0 * 111.31949, 1e-6));
}

TEST_CASE("Damaged world files are refused with their name and line", "[world][terrain]") {
    const auto folder = std::filesystem::temp_directory_path() / "circuit-terrain-test";
    std::filesystem::remove_all(folder);
    std::filesystem::copy(kSource / "assets/world", folder);
    const auto error_after = [&](const char* name, std::string from, const std::string& to) {
        const std::string good = text_of(kSource / "assets/world" / name);
        std::string text = good;
        const auto at = text.find(from);
        REQUIRE(at != std::string::npos);
        text.replace(at, from.size(), to);
        std::ofstream(folder / name, std::ios::binary) << text;
        const auto loaded = world::TerrainFunction::load(folder);
        std::ofstream(folder / name, std::ios::binary) << good;
        REQUIRE_FALSE(loaded);
        return loaded.error().message;
    };
    CHECK_THAT(error_after("world.txt", "\n----", "\n---?"), ContainsSubstring("'?' is no kind of ground"));
    CHECK_THAT(error_after("world.txt", "\n----", "\n---"),
               ContainsSubstring("127 characters instead of 128"));
    CHECK_THAT(error_after("strait.txt", "\n#", "\n" + std::string(96, '~') + "\n#"),
               ContainsSubstring("41 rows instead of 40"));
    CHECK_THAT(error_after("airfields.txt", "440,414", "440,4x4"), ContainsSubstring("airfields.txt:2"));
    CHECK_THAT(error_after("airfields.txt", "3000,16,1", "3000,16,0"), ContainsSubstring("airfields.txt:2"));
    CHECK_THAT(error_after("airfields.txt", "ident", "id"), ContainsSubstring("airfields.txt:1"));
    CHECK(world::TerrainFunction::load(folder));
    std::filesystem::remove_all(folder);
    CHECK_THAT(world::TerrainFunction::load(folder).error().message, ContainsSubstring("world.txt"));
}

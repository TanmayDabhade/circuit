#include "world/airport_buildings.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <vector>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using world::Building;
using world::FieldPositionM;
using world::Pavement;

namespace {

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction loaded =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    return loaded;
}

/// Between the nearest points of two rectangles; 0 if they touch.
double gap_m(const FieldPositionM& from_a, const FieldPositionM& to_a, const FieldPositionM& from_b,
             const FieldPositionM& to_b) {
    return glm::length(glm::max(glm::max(from_a - to_b, from_b - to_a), FieldPositionM(0.0)));
}

} // namespace

TEST_CASE("Buildings stand clear of aircraft, on level ground", "[world][buildings]") {
    for (const world::Airfield& airfield : terrain().airfields()) {
        CAPTURE(airfield.ident);
        const auto layout = world::airport_layout(airfield);
        const auto buildings = world::airport_buildings(airfield);
        CHECK(std::ranges::count(buildings, Building::Kind::kTower, &Building::kind) == 1);
        const auto hangars = std::ranges::count(buildings, Building::Kind::kHangar, &Building::kind);
        CHECK((hangars * 4 >= airfield.stands && hangars * 4 < airfield.stands + 4));
        for (std::size_t i = 0; i < buildings.size(); ++i) {
            const Building& building = buildings[i];
            for (const Pavement& pavement : layout.pavements) {
                CHECK(gap_m(building.from_m, building.to_m, pavement.from_m, pavement.to_m) > 20.0);
            }
            for (std::size_t k = i + 1; k < buildings.size(); ++k) {
                CHECK(gap_m(building.from_m, building.to_m, buildings[k].from_m, buildings[k].to_m) > 10.0);
            }
            for (const FieldPositionM& corner : {building.from_m, building.to_m}) {
                const auto ground = terrain().at(world::map_from_field(airfield, corner));
                CHECK_FALSE(ground.water);
                CHECK_THAT(ground.height_m, WithinAbs(airfield.elevation_m, 1e-6));
            }
        }
    }
}

TEST_CASE("The mesh of the buildings fills their outlines and faces outwards", "[world][buildings]") {
    for (const int side : {1, -1}) {
        CAPTURE(side);
        world::Airfield airfield;
        airfield.length_m = 3000.0;
        airfield.stands = 16;
        airfield.apron_side = side;
        for (const Building& building : world::airport_buildings(airfield)) {
            core::MeshData mesh;
            world::add_buildings(mesh, {building});
            glm::dvec3 low(1e9);
            glm::dvec3 high(-1e9);
            for (const glm::vec3& position : mesh.positions) {
                low = glm::min(low, glm::dvec3(position));
                high = glm::max(high, glm::dvec3(position));
            }
            // Doors, windows and letters stand out by a few centimetres.
            CHECK_THAT(low.x, WithinAbs(building.from_m.x, 0.1));
            CHECK_THAT(high.x, WithinAbs(building.to_m.x, 0.1));
            CHECK_THAT(-high.z, WithinAbs(building.from_m.y, 0.1));
            CHECK_THAT(-low.z, WithinAbs(building.to_m.y, 0.1));
            CHECK_THAT(low.y, WithinAbs(0.0, 1e-6));
            CHECK_THAT(high.y, WithinAbs(building.height_m, 1e-4));

            // Whatever lies in the plane of an outer wall faces away from the building.
            const glm::dvec3 middle = (low + high) / 2.0;
            const glm::dvec3 half = (high - low) / 2.0;
            int outer = 0;
            for (std::size_t i = 0; i < mesh.positions.size(); i += 4) {
                const glm::dvec3 normal(mesh.normals[i]);
                const glm::dvec3 centre =
                    (glm::dvec3(mesh.positions[i]) + glm::dvec3(mesh.positions[i + 2])) / 2.0 - middle;
                for (const int axis : {0, 2}) {
                    if (std::abs(normal[axis]) > 0.99 && std::abs(centre[axis]) > half[axis] - 0.2) {
                        CHECK(normal[axis] * centre[axis] > 0.0);
                        ++outer;
                    }
                }
            }
            CHECK(outer >= 4);
        }
    }
}

TEST_CASE("Service areas and perimeter leave the aircraft routes clear", "[world][buildings]") {
    for (const auto& field : terrain().airfields()) {
        CAPTURE(field.ident);
        const auto layout = world::airport_layout(field);
        const auto buildings = world::airport_buildings(field);
        for (auto kind : {Building::Kind::kWorkshop, Building::Kind::kOperations, Building::Kind::kShed})
            REQUIRE(std::ranges::count(buildings, kind, &Building::kind) >= 1);
        core::MeshData mesh;
        world::add_airbase_details(mesh, field, layout);
        REQUIRE_FALSE(mesh.positions.empty());
        REQUIRE(mesh.positions.size() == mesh.normals.size());
        REQUIRE(mesh.positions.size() == mesh.colors.size());
        REQUIRE(mesh.positions.size() == mesh.uvs.size());
        CHECK(mesh.positions.size() < 65000);
        CHECK(std::ranges::all_of(mesh.indices, [&](auto i) { return i < mesh.positions.size(); }));
        CHECK(
            std::ranges::all_of(mesh.normals, [](auto n) { return std::abs(glm::length(n) - 1.F) < 1e-4F; }));
        // The workshop forecourt must face up so back-face culling leaves it visible.
        bool forecourt = false;
        for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
            const auto& p = mesh.positions[i];
            if (std::abs(p.x) == 355.F && p.y > 0 && mesh.normals[i].y > .99F)
                forecourt = true;
        }
        CHECK(forecourt);
        int equipment = 0;
        int blocked = 0;
        for (const auto& p : mesh.positions) {
            if (p.y < .1F)
                continue;
            const double x = p.x * static_cast<double>(field.apron_side);
            if (x > 300 && x < 330)
                ++equipment;
            if (layout.surface_at({p.x, -p.z}) == simulation::SurfaceKind::kRunway ||
                (x > 160 && x < 201 && std::abs(p.z) < field.length_m / 2) ||
                (x > 200 && x < 300 && std::abs(p.z) < field.stands * 22.5) ||
                (x > 200 && x < 300 && std::abs(std::abs(p.z) - (field.stands * 22.5 + 36)) < 18))
                ++blocked;
        }
        CHECK(blocked == 0);
        CHECK(equipment > 0);
    }
}

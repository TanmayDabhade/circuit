#include "world/airfield.h"
#include "world/airport_layout.h"
#include "world/terrain_surface.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <set>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using simulation::SurfaceKind;
using world::AirportLayout;
using Kind = world::TaxiNode::Kind;

namespace {

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction loaded =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    return loaded;
}

const world::TaxiNode& node(const AirportLayout& layout, int index) {
    return layout.nodes.at(static_cast<std::size_t>(index));
}

/// All nodes that can be reached from one without going through a node of the kind `closed`.
std::set<int> reachable(const AirportLayout& layout, int start, Kind closed) {
    std::set<int> seen{start};
    std::vector<int> open{start};
    while (!open.empty()) {
        const int here = open.back();
        open.pop_back();
        for (const auto& edge : layout.edges) {
            if (edge.from != here && edge.to != here) {
                continue;
            }
            const int next = edge.from == here ? edge.to : edge.from;
            if (node(layout, next).kind != closed && seen.insert(next).second) {
                open.push_back(next);
            }
        }
    }
    return seen;
}

} // namespace

TEST_CASE("The mown grass surrounds all pavement and the approach lights on level ground",
          "[world][airport]") {
    for (const world::Airfield& airfield : terrain().airfields()) {
        CAPTURE(airfield.ident);
        const world::AirportLayout layout = world::airport_layout(airfield);
        const core::MeshData mesh = world::grounds_mesh(layout);
        glm::vec3 low = mesh.positions.front();
        glm::vec3 high = low;
        for (const glm::vec3& position : mesh.positions) {
            low = glm::min(low, position);
            high = glm::max(high, position);
            CHECK(position.y == 0.0F);
            CHECK(glm::length(position) < 2500.0F); // Farther out the terrain is no longer level.
        }
        for (const world::Pavement& pavement : layout.pavements) {
            CHECK(pavement.from_m.x > low.x + 100.0F);
            CHECK(pavement.to_m.x < high.x - 100.0F);
        }
        CHECK(high.z >= airfield.length_m / 2.0 + 900.0);
        CHECK(low.z <= -airfield.length_m / 2.0 - 900.0);
        for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
            const glm::vec3 a = mesh.positions[mesh.indices[i]];
            CHECK(glm::cross(mesh.positions[mesh.indices[i + 1]] - a, mesh.positions[mesh.indices[i + 2]] - a)
                      .y > 0.0F);
        }
    }
}

TEST_CASE("Every stand of every airport connects to the runway, past a holding position",
          "[world][airport]") {
    REQUIRE(terrain().airfields().size() == 22);
    for (const world::Airfield& airfield : terrain().airfields()) {
        CAPTURE(airfield.ident);
        const AirportLayout layout = world::airport_layout(airfield);
        REQUIRE(layout.stands.size() == static_cast<std::size_t>(airfield.stands));
        for (const int stand : layout.stands) {
            const auto count = [&](const std::set<int>& nodes, Kind kind) {
                return std::ranges::count_if(nodes, [&](int i) { return node(layout, i).kind == kind; });
            };
            // Nothing is closed by kStand here: a stand is never on the way to another place.
            const auto open = reachable(layout, stand, Kind::kStand);
            CHECK(count(open, Kind::kRunway) == 4);
            CHECK(count(open, Kind::kHold) == 4);
            CHECK(count(reachable(layout, stand, Kind::kHold), Kind::kRunway) == 0);
        }
    }
}

TEST_CASE("Taxi lines run on pavement, on level ground", "[world][airport]") {
    const world::TerrainSurface surface(terrain());
    for (const world::Airfield& airfield : terrain().airfields()) {
        CAPTURE(airfield.ident);
        const AirportLayout layout = world::airport_layout(airfield);
        for (const auto& edge : layout.edges) {
            const glm::dvec2 from = node(layout, edge.from).position_m;
            const glm::dvec2 to = node(layout, edge.to).position_m;
            const glm::dvec2 across =
                glm::length(to - from) > 0.0
                    ? glm::dvec2(-(to - from).y, (to - from).x) / glm::length(to - from) * 10.0
                    : glm::dvec2(0.0);
            for (int i = 0; i <= 10; ++i) {
                // 10 m to either side is more than the main wheels of any aircraft here need.
                for (const double offset : {-1.0, 0.0, 1.0}) {
                    const glm::dvec2 place = from + (to - from) * (i / 10.0) + across * offset;
                    REQUIRE(layout.surface_at(place) != SurfaceKind::kTerrain);
                    const auto sample =
                        surface.sample(world::geodetic_from_map(world::map_from_field(airfield, place), 0.0));
                    REQUIRE(sample.kind == layout.surface_at(place));
                    REQUIRE_THAT(sample.height_m, WithinAbs(airfield.elevation_m, 0.01));
                }
            }
        }
        for (const auto& pavement : layout.pavements) {
            for (const auto& corner : {pavement.from_m, pavement.to_m}) {
                const auto ground = terrain().at(world::map_from_field(airfield, corner));
                CHECK_FALSE(ground.water);
                CHECK_THAT(ground.height_m, WithinAbs(airfield.elevation_m, 1e-6));
            }
        }
    }
}

TEST_CASE("An airport follows the layout table", "[world][airport]") {
    world::Airfield airfield;
    airfield.length_m = 3000.0;
    airfield.stands = 16;
    airfield.apron_side = -1;
    airfield.heading_rad = glm::radians(90.0);
    const AirportLayout layout = world::airport_layout(airfield);

    // Left of a runway to the east is north, and the map's y points south.
    const glm::dvec2 north_km = world::map_from_field(airfield, {-1000.0, 0.0});
    CHECK_THAT(north_km.x, WithinAbs(0.0, 1e-12));
    CHECK_THAT(north_km.y, WithinAbs(-1.0, 1e-12));
    CHECK(glm::length(world::field_from_map(airfield, world::map_from_field(airfield, {12.0, -700.0})) -
                      glm::dvec2(12.0, -700.0)) < 1e-9);

    CHECK(layout.surface_at({22.4, 1499.0}) == SurfaceKind::kRunway);
    CHECK(layout.surface_at({-23.0, 1470.0}) == SurfaceKind::kTaxiway); // The link at the end...
    CHECK(layout.surface_at({23.0, 1470.0}) == SurfaceKind::kTaxiway); // ...continues across to the parallel.
    CHECK(layout.surface_at({-100.0, 500.0}) == SurfaceKind::kTaxiway);
    CHECK(layout.surface_at({-100.0, 250.0}) == SurfaceKind::kTerrain);
    CHECK(layout.surface_at({-180.0, 0.0}) == SurfaceKind::kTaxiway);
    CHECK(layout.surface_at({-329.0, 359.0}) == SurfaceKind::kTaxiway);
    CHECK(layout.surface_at({-331.0, 0.0}) == SurfaceKind::kTerrain);
    CHECK_THAT(node(layout, layout.stands[1]).position_m.y - node(layout, layout.stands[0]).position_m.y,
               WithinAbs(45.0, 1e-9));
    CHECK_THAT(layout.stand_heading_rad, WithinAbs(glm::radians(90.0), 1e-12)); // To the runway.

    for (std::size_t i = 0; i < layout.pavements.size(); ++i) {
        for (std::size_t j = 0; j < i; ++j) {
            const glm::dvec2 overlap = glm::min(layout.pavements[i].to_m, layout.pavements[j].to_m) -
                                       glm::max(layout.pavements[i].from_m, layout.pavements[j].from_m);
            CHECK(std::min(overlap.x, overlap.y) <= 0.0); // Overlapping pavement would flicker.
        }
    }
}

TEST_CASE("Runways are named after their direction", "[world][airport]") {
    const auto names = [](double degrees) {
        world::Airfield airfield;
        airfield.heading_rad = glm::radians(degrees);
        return world::runway_designator(airfield) + "/" + world::runway_designator(airfield, true);
    };
    CHECK(names(90.0) == "09/27");
    CHECK(names(20.0) == "02/20");
    CHECK(names(180.0) == "18/36");
    CHECK(names(0.0) == "36/18");
    CHECK(names(357.0) == "36/18");
}

TEST_CASE("Taxiways are drawn where wheels find them", "[world][airport]") {
    world::Airfield airfield;
    airfield.length_m = 3000.0;
    airfield.stands = 16;
    for (const int side : {-1, 1}) {
        airfield.apron_side = side;
        const AirportLayout layout = world::airport_layout(airfield);
        const core::MeshData mesh = world::taxiway_mesh(layout, 7.5);
        double area_m2 = 0.0;
        for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
            const glm::dvec3 a = mesh.positions[mesh.indices[i]];
            const glm::dvec3 b = mesh.positions[mesh.indices[i + 1]];
            const glm::dvec3 c = mesh.positions[mesh.indices[i + 2]];
            const glm::dvec3 normal = glm::cross(b - a, c - a);
            CHECK(normal.y > 0.0);
            area_m2 += normal.y / 2.0;
            const glm::dvec3 middle = (a + b + c) / 3.0;
            CHECK(layout.surface_at({middle.x, -middle.z}) == SurfaceKind::kTaxiway);
        }
        // Parallel taxiway, extended apron, four primary links and two cross-field links.
        CHECK_THAT(area_m2,
                   WithinAbs(23.0 * 2963.0 + 138.5 * 864.0 + 4.0 * 23.0 * 138.5 + 2.0 * 23.0 * 320.0, 1.0));

        const world::FlatAirfieldSurface flat({0.0, 0.0, 0.0}, {}, layout);
        const auto kind = [&](const glm::dvec3& local) {
            return flat.sample(simulation::geodetic_from_ecef(flat.frame().position_to_ecef(local))).kind;
        };
        CHECK(kind({side * 280.0, 0.0, 0.0}) == SurfaceKind::kTaxiway);
        CHECK(kind({side * -280.0, 0.0, 0.0}) == SurfaceKind::kTerrain);
        CHECK(kind({0.0, 0.0, -1400.0}) == SurfaceKind::kRunway);
    }
}

// The frames in which the world is drawn: turned to a runway, and moving with the aircraft.
#include "game/flight_cameras.h"
#include "game/render_anchor.h"
#include "game/starting_airfield.h"
#include "world/airfield.h"
#include "world/field_frame.h"
#include "world/terrain_surface.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

using namespace circuit;
using Catch::Matchers::WithinAbs;

namespace {

/// Two positions of double precision in ECEF, whose numbers are up to 6.4e6 m, with a few operations between.
constexpr double kRoundingM = 1e-8;

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction loaded =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    return loaded;
}

glm::dvec3 on_map(double x_km, double y_km, double height_m) {
    return simulation::ecef_from_geodetic(world::geodetic_from_map({x_km, y_km}, height_m));
}

} // namespace

TEST_CASE("The frame of a runway points along its heading", "[world]") {
    const simulation::GeodeticPosition centre{glm::radians(47.0), glm::radians(8.0), 450.0};
    const simulation::LocalFrame level(centre);
    for (const double heading_deg : {0.0, 90.0, 137.0, 270.0}) {
        CAPTURE(heading_deg);
        const double heading = glm::radians(heading_deg);
        const world::FieldFrame field(centre, heading);
        const glm::dvec3 east_up_south = level.position_to_local(field.position_to_ecef({0.0, 5.0, -1000.0}));
        CHECK_THAT(east_up_south.x, WithinAbs(1000.0 * std::sin(heading), kRoundingM));
        CHECK_THAT(east_up_south.y, WithinAbs(5.0, kRoundingM));
        CHECK_THAT(east_up_south.z, WithinAbs(-1000.0 * std::cos(heading), kRoundingM));

        const glm::dvec3 place(-120.0, 3.0, 800.0);
        CHECK(glm::distance(field.position_to_local(field.position_to_ecef(place)), place) < kRoundingM);
        CHECK(glm::distance(field.vector_to_local(field.vector_to_ecef(place)), place) < kRoundingM);
    }
}

TEST_CASE("Pavement lies on the ground of every airport", "[world][terrain]") {
    const world::TerrainSurface surface(terrain());
    constexpr double kRaisedM = 0.02;
    for (const world::Airfield& airfield : terrain().airfields()) {
        CAPTURE(airfield.ident);
        const world::AirportLayout layout = world::airport_layout(airfield);
        const auto placed = world::place_on_field(world::taxiway_mesh(layout, 3.0), airfield, kRaisedM);
        double worst_m = 0.0;
        int off_pavement = 0;
        // Middles of triangles: their corners lie on the edge, where either kind of surface is right.
        for (std::size_t i = 0; i < placed.mesh.indices.size(); i += 3) {
            glm::dvec3 middle(0.0);
            for (std::size_t k = 0; k < 3; ++k) {
                middle += glm::dvec3(placed.mesh.positions[placed.mesh.indices[i + k]]) / 3.0;
            }
            const auto place = simulation::geodetic_from_ecef(placed.centre_ecef_m + middle);
            const auto ground = surface.sample(place);
            worst_m = std::max(worst_m, std::abs(place.height_m - ground.height_m - kRaisedM));
            off_pavement += ground.kind == simulation::SurfaceKind::kTerrain ? 1 : 0;
        }
        // Flat pieces of 100 m sag 0.2 mm and the ground's cells of 19 m next to nothing; positions in float
        // are good to 0.1 mm at 1.5 km.
        CHECK(worst_m < 0.0005);
        CHECK(off_pavement == 0);
    }
}

TEST_CASE("Flights start at an airport of the world", "[game][terrain]") {
    const world::Airfield start = game::starting_airfield();
    const auto& all = terrain().airfields();
    const auto found = std::ranges::find(all, start.ident, &world::Airfield::ident);
    REQUIRE(found != all.end());
    CHECK(found->name == start.name);
    CHECK(found->centre_km == start.centre_km);
    CHECK(found->elevation_m == start.elevation_m);
    CHECK(found->heading_rad == start.heading_rad);
    CHECK(found->length_m == start.length_m);
    CHECK(found->stands == start.stands);
    CHECK(found->apron_side == start.apron_side);
}

TEST_CASE("The render frame follows the aircraft and carries places over", "[game]") {
    game::RenderAnchor anchor(on_map(100.0, 400.0, 3000.0));
    int moves = 0;
    // 1,000 km in steps of 50 m, which no aircraft exceeds in a frame.
    for (double x_km = 100.0; x_km < 1100.0; x_km += 0.05) {
        const glm::dvec3 aircraft = on_map(x_km, 400.0, 3000.0);
        const glm::dvec3 beside = on_map(x_km + 0.3, 400.2, 100.0);
        const glm::dvec3 before = anchor.frame().position_to_local(beside);
        if (const auto moved = anchor.follow(aircraft)) {
            ++moves;
            const glm::dvec3 carried(*moved * glm::dvec4(before, 1.0));
            REQUIRE(glm::distance(carried, anchor.frame().position_to_local(beside)) < kRoundingM);
        }
        const glm::dvec3 local = anchor.frame().position_to_local(aircraft);
        REQUIRE(std::hypot(local.x, local.z) < game::RenderAnchor::kMoveAfterM);
        // Height above the ellipsoid: 200 m from the origin the Earth has fallen away by 3 mm.
        REQUIRE_THAT(local.y, WithinAbs(3000.0, 0.004));
    }
    CHECK(moves > 4000); // 1,000 km / 200 m, or the first step beyond it.
    CHECK_FALSE(anchor.follow(on_map(1099.95, 400.0, 0.0)));
}

TEST_CASE("Cameras stay above ground that is not at zero", "[camera]") {
    // A slope that rises to the east from 700 m.
    const auto ground = [](const glm::dvec3& place) { return 700.0 + 0.3 * place.x; };
    game::AircraftPose aircraft;
    aircraft.position_m = {0.0, 702.0, 0.0};
    aircraft.velocity_m_s = {0.0, 0.0, -60.0};
    game::FlightCameras cameras(aircraft, ground);
    for (const char* name :
         {"quarter", "left", "right", "front", "rear", "runway", "chase", "cockpit", "flyby"}) {
        CAPTURE(name);
        REQUIRE(game::FlightCameras::has_view(name));
        cameras.select_view(name);
        cameras.update({}, 0.016, aircraft);
        const glm::dvec3 place(cameras.view().render_from_camera[3]);
        CHECK(place.y - ground(place) >= game::kLowestCameraM - 1e-9);
        CHECK(glm::distance(place, aircraft.position_m) < 1000.0);
    }
}

TEST_CASE("Fixed views turn with the aircraft", "[camera]") {
    game::AircraftPose aircraft;
    aircraft.position_m = {0.0, 2.0, 0.0};
    aircraft.render_from_body =
        glm::angleAxis(glm::radians(-90.0), glm::dvec3(0.0, 1.0, 0.0)); // To the east.
    game::FlightCameras cameras(aircraft);
    cameras.select_view("left");
    CHECK(cameras.view().render_from_camera[3].z < -15.0); // Its left is north.
    cameras.select_view("front");
    CHECK(cameras.view().render_from_camera[3].x > 10.0);
}

TEST_CASE("A move of the render frame does not move any camera", "[camera]") {
    const glm::dvec3 start = on_map(300.0, 400.0, 1500.0);
    for (const char* name : {"left", "chase", "cockpit", "flyby"}) {
        CAPTURE(name);
        game::RenderAnchor anchor(start);
        const auto pose_at = [&anchor](const glm::dvec3& ecef) {
            game::AircraftPose pose;
            pose.position_m = anchor.frame().position_to_local(ecef);
            pose.render_from_body =
                anchor.frame().local_from_ecef() *
                simulation::LocalFrame(simulation::geodetic_from_ecef(ecef)).ecef_from_local();
            pose.velocity_m_s = pose.render_from_body * glm::dvec3(0.0, 0.0, -200.0);
            return pose;
        };
        game::FlightCameras cameras(pose_at(start));
        cameras.select_view(name);
        cameras.update({}, 0.016, pose_at(start));

        const glm::dvec3 next = on_map(300.0, 399.79, 1500.0); // 210 m to the north.
        const auto old_frame = anchor.frame();
        game::FlightCameras stayed = cameras;
        stayed.update({}, 0.016, pose_at(next));
        const glm::dvec3 expected =
            old_frame.position_to_ecef(glm::dvec3(stayed.view().render_from_camera[3]));
        const auto moved = anchor.follow(next);
        REQUIRE(moved);
        cameras.carry(*moved);
        cameras.update({}, 0.016, pose_at(next));
        const glm::dvec3 carried =
            anchor.frame().position_to_ecef(glm::dvec3(cameras.view().render_from_camera[3]));
        // "Up" turns by 210 m / 6,371 km = 3.3e-5 rad; at the inspection camera's 20 m that is 0.7 mm. The
        // aircraft's distance matters for the fly-by camera, which looks for its next place in the new frame.
        CHECK(glm::distance(carried, expected) < 0.001 + 3.3e-5 * glm::distance(carried, next));
    }
}

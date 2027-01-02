#include "aircraft/aircraft_definition.h"
#include "engine/input/input_state.h"
#include "game/control_source.h"
#include "game/flight_plan.h"
#include "game/flight_start.h"
#include "game/flight_step.h"
#include "halden.h"
#include "world/airfield.h"
#include "world/airport_layout.h"
#include "world/terrain_function.h"
#include "world/terrain_surface.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>

using namespace circuit;
using Catch::Matchers::WithinAbs;

namespace {

simulation::AircraftConfiguration configuration(const std::string& id) {
    return aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                 "assets/aircraft" / id / "aircraft.cfg")
        .value();
}

const world::FlatAirfieldSurface& airfield() {
    static const world::FlatAirfieldSurface surface({0.0, -2.6, 0.0}, world::RunwayDefinition{});
    return surface;
}

game::FlightStart start_in_air(const simulation::AircraftConfiguration& aircraft) {
    return game::flight_start(game::StartPlace::kAir, aircraft, halden(), airfield().frame(), airfield())
        .value();
}

} // namespace

TEST_CASE("An airborne start flies level over the runway with hands off", "[game][start]") {
    const auto f16 = configuration("f16c");
    const auto start = start_in_air(f16);
    CHECK_FALSE(start.state.on_ground);
    simulation::AircraftSimulation aircraft(f16, start.state);
    auto pilot = game::ControlSource::create({}, "f16c", "abc", 1, start.levers);
    REQUIRE(pilot);
    const double height_m = simulation::geodetic_from_ecef(start.state.position_ecef_m).height_m;
    double nearest_m = 1e9;
    for (int step = 0; step < 60 * 60; ++step) {
        game::step_in_standard_air(aircraft, pilot.value().next(input::InputState{}), airfield());
        // The 10 m of backlog task D6.
        REQUIRE_THAT(simulation::geodetic_from_ecef(aircraft.state().position_ecef_m).height_m,
                     WithinAbs(height_m, 10.0));
        const glm::dvec3 local = airfield().frame().position_to_local(aircraft.state().position_ecef_m);
        nearest_m = std::min(nearest_m, std::hypot(local.x, local.z));
    }
    CHECK(nearest_m < 10.0); // 1.1 m of travel between steps, and the rest is drift.
    CHECK(aircraft.state().gear_extension == 0.0);
}

TEST_CASE("An airborne aircraft answers the stick", "[game][start]") {
    const auto f16 = configuration("f16c");
    const auto start = start_in_air(f16);
    simulation::AircraftSimulation aircraft(f16, start.state);
    auto controls = start.levers;
    controls.pitch = 0.5;
    controls.throttle = 1.0;
    for (int step = 0; step < 3 * 60; ++step) {
        game::step_in_standard_air(aircraft, controls, airfield());
    }
    CHECK(airfield().frame().vector_to_local(aircraft.state().velocity_ecef_m_s).y > 20.0);
}

TEST_CASE("Every aircraft can start in the air, and fixed gear stays down", "[game][start]") {
    for (const std::string id : {"f16c", "f22a", "f18c", "f35a", "f15e", "c172s", "da40ng"}) {
        CAPTURE(id);
        const auto aircraft = configuration(id);
        const auto start =
            game::flight_start(game::StartPlace::kAir, aircraft, halden(), airfield().frame(), airfield());
        REQUIRE(start);
        CHECK(start.value().state.gear_extension == (aircraft.retractable_gear ? 0.0 : 1.0));
        CHECK(start.value().levers.throttle > 0.0);
        CHECK(start.value().levers.throttle < 1.0);
    }
}

TEST_CASE("An aircraft that cannot fly level is an error", "[game][start]") {
    auto heavy = configuration("c172s");
    heavy.payload_mass_kg = 50'000.0;
    CHECK_FALSE(game::flight_start(game::StartPlace::kAir, heavy, halden(), airfield().frame(), airfield()));
}

TEST_CASE("A recording made in the air is refused on the runway", "[game][replay]") {
    const auto file = std::filesystem::temp_directory_path() / "circuit_test_start.txt";
    game::CommandLine options;
    options.start = game::StartPlace::kAir;
    options.record = file;
    REQUIRE(game::ControlSource::create(options, "f16c", "abc", 1, {}).value().finish());
    auto pilot = game::ControlSource::create(options, "f16c", "abc", 1, {});
    REQUIRE(pilot);
    pilot.value().next(input::InputState{});
    REQUIRE(pilot.value().finish());

    options.record.reset();
    options.replay = file;
    CHECK(game::ControlSource::create(options, "f16c", "abc", 1, {}));
    options.start = game::StartPlace::kRunway;
    const auto refused = game::ControlSource::create(options, "f16c", "abc", 1, {});
    REQUIRE_FALSE(refused);
    CHECK_THAT(refused.error().message, Catch::Matchers::ContainsSubstring("--start air --airport BHAL"));
    std::filesystem::remove(file);
}

TEST_CASE("A flight can start at every airport of the world", "[game][start][terrain]") {
    const auto world =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    const world::TerrainSurface ground(world);
    const auto f16 = configuration("f16c");
    for (const world::Airfield& airport : world.airfields()) {
        CAPTURE(airport.ident);
        const world::FieldFrame field = game::field_frame(airport);
        const world::AirportLayout layout = world::airport_layout(airport);
        for (const game::StartPlace place : {game::StartPlace::kRunway, game::StartPlace::kStand}) {
            const auto start = game::flight_start(place, f16, airport, field, ground).value();
            CHECK(start.state.on_ground);
            const glm::dvec3 local = field.position_to_local(start.state.position_ecef_m);
            const glm::dvec3 nose =
                field.vector_to_local(start.state.ecef_from_body * glm::dvec3(0.0, 0.0, -1.0));
            const auto surface = layout.surface_at({local.x, -local.z});
            if (place == game::StartPlace::kRunway) {
                CHECK((surface == simulation::SurfaceKind::kRunway));
                CHECK_THAT(local.x, WithinAbs(0.0, 1e-3));
                CHECK_THAT(local.z, WithinAbs(airport.length_m / 2.0 - 120.0, 1e-3));
                CHECK(nose.z < -0.99); // Along the runway.
            } else {
                CHECK((surface != simulation::SurfaceKind::kTerrain));
                CHECK(local.x * airport.apron_side > 100.0);
                CHECK(nose.x * airport.apron_side < -0.99); // To the taxiway.
            }
        }
        const auto start = game::flight_start(game::StartPlace::kAir, f16, airport, field, ground).value();
        // Hands off it flies straight and level over the runway's middle and beyond.
        double lowest_m = 1e9;
        for (double along_m = 6000.0; along_m > -6000.0; along_m -= 50.0) {
            auto below = simulation::geodetic_from_ecef(field.position_to_ecef({0.0, 0.0, along_m}));
            lowest_m = std::min(lowest_m, airport.elevation_m + 600.0 - ground.sample(below).height_m);
        }
        CHECK(lowest_m > 300.0); // The 1,000 ft that instrument procedures keep above obstacles.
        CHECK_FALSE(start.state.on_ground);
    }
}

TEST_CASE("Only known airports can be flown from", "[game][start]") {
    const std::vector airports{halden()};
    game::CommandLine options;
    CHECK(game::flight_plan(options, airports).value().airport.ident == "BHAL");
    options.airport = "XXXX";
    const auto refused = game::flight_plan(options, airports);
    REQUIRE_FALSE(refused);
    CHECK_THAT(refused.error().message, Catch::Matchers::ContainsSubstring("BHAL  Halden Air Base"));
}

TEST_CASE("The aircraft that can be flown are those with a 3D model", "[game]") {
    const auto folder = std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/aircraft";
    const auto choices = game::load_aircraft_choices(folder).value();
    std::size_t folders = 0;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        folders += entry.is_directory() ? 1 : 0;
    }
    CHECK(choices.size() == folders);
    CHECK(choices.front().name == "F-16C Fighting Falcon");
    for (const auto& choice : choices) {
        CAPTURE(choice.id);
        CHECK(choice.has_model ==
              bool(aircraft::load_aircraft_definition(folder / choice.id / "aircraft.cfg")));
    }
    CHECK_FALSE(game::load_aircraft_choices(folder / "nowhere"));
}

TEST_CASE("A recording made at another airport is refused", "[game][replay]") {
    const auto file = std::filesystem::temp_directory_path() / "circuit_test_airport.txt";
    game::CommandLine options;
    options.airport = "BSTR";
    options.record = file;
    auto pilot = game::ControlSource::create(options, "f16c", "abc", 1, {});
    REQUIRE(pilot);
    pilot.value().next(input::InputState{});
    REQUIRE(pilot.value().finish());

    options.record.reset();
    options.replay = file;
    CHECK(game::ControlSource::create(options, "f16c", "abc", 1, {}));
    options.airport = "BHAL";
    const auto refused = game::ControlSource::create(options, "f16c", "abc", 1, {});
    REQUIRE_FALSE(refused);
    CHECK_THAT(refused.error().message, Catch::Matchers::ContainsSubstring("--start runway --airport BSTR"));
    std::filesystem::remove(file);
}

TEST_CASE("Players start apart from each other", "[start]") {
    const auto place = GENERATE(game::StartPlace::kRunway, game::StartPlace::kStand, game::StartPlace::kAir);
    const auto aircraft = configuration("f16c");
    std::vector<glm::dvec3> places;
    for (std::size_t slot = 0; slot < 16; ++slot) {
        const auto start =
            game::flight_start(place, aircraft, halden(), airfield().frame(), airfield(), nullptr, slot);
        REQUIRE(start);
        places.push_back(start.value().state.position_ecef_m);
        for (std::size_t other = 0; other < slot; ++other) {
            CAPTURE(slot, other);
            // The widest aircraft spans 13.6 m.
            CHECK(glm::distance(places[slot], places[other]) > 20.0);
        }
    }
}

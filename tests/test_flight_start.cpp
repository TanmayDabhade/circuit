#include "aircraft/aircraft_definition.h"
#include "engine/input/input_state.h"
#include "game/control_source.h"
#include "game/flight_start.h"
#include "game/flight_step.h"
#include "world/airfield.h"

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
    return game::flight_start(game::StartPlace::kAir, aircraft, airfield().frame(), airfield()).value();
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
    for (const std::string id : {"f16c", "f18c", "c172s", "da40ng"}) {
        CAPTURE(id);
        const auto aircraft = configuration(id);
        const auto start =
            game::flight_start(game::StartPlace::kAir, aircraft, airfield().frame(), airfield());
        REQUIRE(start);
        CHECK(start.value().state.gear_extension == (aircraft.retractable_gear ? 0.0 : 1.0));
        CHECK(start.value().levers.throttle > 0.0);
        CHECK(start.value().levers.throttle < 1.0);
    }
}

TEST_CASE("An aircraft that cannot fly level is an error", "[game][start]") {
    auto heavy = configuration("c172s");
    heavy.payload_mass_kg = 50'000.0;
    CHECK_FALSE(game::flight_start(game::StartPlace::kAir, heavy, airfield().frame(), airfield()));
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
    CHECK_THAT(refused.error().message, Catch::Matchers::ContainsSubstring("--start air"));
    std::filesystem::remove(file);
}

#include "aircraft/aircraft_definition.h"
#include "engine/input/input_state.h"
#include "game/control_source.h"
#include "game/flight.h"
#include "game/flight_rules.h"
#include "halden.h"
#include "world/airfield.h"

#include <catch_amalgamated.hpp>
#include <cstring>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <limits>

using namespace circuit;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;
using game::CrashCause;

namespace {

constexpr double kFeetPerMinute = 0.3048 / 60.0;

simulation::AircraftConfiguration configuration(const std::string& id) {
    return aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                 "assets/aircraft" / id / "aircraft.cfg")
        .value();
}

const world::FlatAirfieldSurface& airfield() {
    static const world::FlatAirfieldSurface surface({0.0, -2.6, 0.0}, world::RunwayDefinition{});
    return surface;
}

struct Arrival {
    double height_m = 5.0; ///< Of the origin.
    double speed_m_s = 75.0;
    double sink_m_s = 1.0;
    double pitch_rad = glm::radians(8.0);
    double bank_rad = 0.0;
    double heading_rad = 0.0; ///< The aircraft always goes north.
    double east_m = 0.0;
    double gear = 1.0;
};

game::Flight arriving(const std::string& id, const Arrival& arrival) {
    game::FlightStart start;
    start.state.position_ecef_m =
        airfield().frame().position_to_ecef({arrival.east_m, arrival.height_m, 1000.0});
    start.state.velocity_ecef_m_s =
        airfield().frame().vector_to_ecef({0.0, -arrival.sink_m_s, -arrival.speed_m_s});
    start.state.ecef_from_body =
        airfield().frame().ecef_from_local() *
        simulation::local_from_body(arrival.heading_rad, arrival.pitch_rad, arrival.bank_rad);
    start.state.fuel_kg = 500.0;
    start.state.gear_extension = arrival.gear;
    start.levers.gear_down = arrival.gear == 1.0;
    return game::Flight::create(configuration(id), start, airfield().frame()).value();
}

/// Hands off until the wheels touch.
void fly_to_the_ground(game::Flight& flight) {
    simulation::AircraftControls controls;
    controls.gear_down = flight.simulation().state().gear_extension == 1.0;
    for (int step = 0; step < 60 * 20 && !flight.crash() && !flight.simulation().state().on_ground; ++step) {
        flight.step(controls, airfield());
    }
}

} // namespace

TEST_CASE("Every limit of a touchdown decides on its own", "[game][rules]") {
    const auto limits = game::touchdown_limits(configuration("f16c")).value();
    CHECK_THAT(limits.sink_m_s, WithinAbs(800.0 * kFeetPerMinute, 1e-12));
    CHECK_THAT(limits.nose_up_rad, WithinAbs(glm::radians(15.0), 1e-9));
    const game::Touchdown good{
        1.0, glm::radians(8.0), 0.0, 0.0, 70.0, true, simulation::SurfaceKind::kRunway};
    CHECK_FALSE(game::judge(good, limits));

    struct Row {
        double sink_ft_min, bank_deg, pitch_deg, drift_deg;
        bool gear_down;
        std::optional<CrashCause> expected;
    };
    const Row rows[] = {
        {799.0, 0.0, 8.0, 0.0, true, std::nullopt},
        {801.0, 0.0, 8.0, 0.0, true, CrashCause::kSink},
        {200.0, 11.9, 8.0, 0.0, true, std::nullopt},
        {200.0, -11.9, 8.0, 0.0, true, std::nullopt},
        {200.0, 12.1, 8.0, 0.0, true, CrashCause::kBank},
        {200.0, -12.1, 8.0, 0.0, true, CrashCause::kBank},
        {200.0, 0.0, -3.9, 0.0, true, std::nullopt},
        {200.0, 0.0, -4.1, 0.0, true, CrashCause::kNoseLow},
        {200.0, 0.0, 14.9, 0.0, true, std::nullopt},
        {200.0, 0.0, 15.1, 0.0, true, CrashCause::kTailStrike},
        {200.0, 0.0, 35.0, 0.0, true, CrashCause::kTailStrike}, // The case of defect P04.
        {200.0, 0.0, 8.0, 16.9, true, std::nullopt},
        {200.0, 0.0, 8.0, 17.1, true, CrashCause::kDrift},
        {200.0, 0.0, 8.0, 0.0, false, CrashCause::kGearNotDown},
        {900.0, 40.0, 8.0, 0.0, false, CrashCause::kGearNotDown}, // The first cause is the one to learn from.
    };
    for (const Row& row : rows) {
        CAPTURE(row.sink_ft_min, row.bank_deg, row.pitch_deg, row.drift_deg, row.gear_down);
        game::Touchdown touchdown = good;
        touchdown.sink_m_s = row.sink_ft_min * kFeetPerMinute;
        touchdown.bank_rad = glm::radians(row.bank_deg);
        touchdown.pitch_rad = glm::radians(row.pitch_deg);
        touchdown.drift_rad = glm::radians(row.drift_deg);
        touchdown.gear_down = row.gear_down;
        CHECK((game::judge(touchdown, limits) == row.expected));
    }
    game::Touchdown beside = good;
    beside.surface = simulation::SurfaceKind::kTerrain;
    CHECK((game::judge(beside, limits) == CrashCause::kNotARunway));
    beside.ground_speed_m_s = 5.0; // Taxiing over a bump in the grass.
    CHECK_FALSE(game::judge(beside, limits));
    beside.surface = simulation::SurfaceKind::kWater;
    CHECK((game::judge(beside, limits) == CrashCause::kNotARunway));
}

TEST_CASE("All four aircraft have touchdown limits and unknown ones are refused", "[game][rules]") {
    for (const char* id : {"f16c", "f22a", "f18c", "f35a", "f15e", "c172s", "da40ng"}) {
        CAPTURE(id);
        CHECK(game::touchdown_limits(configuration(id)));
    }
    auto unknown = configuration("f16c");
    unknown.id = "glider";
    CHECK_THAT(game::touchdown_limits(unknown).error().message, ContainsSubstring("'glider'"));
}

TEST_CASE("Attitude is measured with the pilot's signs", "[game][rules]") {
    simulation::AircraftState state;
    state.ecef_from_body =
        airfield().frame().ecef_from_local() *
        simulation::local_from_body(glm::radians(10.0), glm::radians(5.0), glm::radians(-7.0));
    state.velocity_ecef_m_s = airfield().frame().vector_to_ecef({0.0, -2.0, -60.0});
    simulation::SurfaceSample ground;
    ground.normal_ecef = airfield().frame().vector_to_ecef({0.0, 1.0, 0.0});
    const auto touchdown = game::touchdown_from(state, 2.0, ground);
    CHECK_THAT(glm::degrees(touchdown.pitch_rad), WithinAbs(5.0, 1e-9));
    CHECK_THAT(glm::degrees(touchdown.bank_rad), WithinAbs(-7.0, 1e-9));
    CHECK_THAT(glm::degrees(touchdown.drift_rad), WithinAbs(10.0, 1e-9));
    CHECK_THAT(touchdown.ground_speed_m_s, WithinAbs(60.0, 1e-9));
}

TEST_CASE("Landings are scored by sink and centreline", "[game][rules]") {
    // max(0, round(1000 - 0.9 * sink_ft_min - 9 * offset_m)), docs/reference/GAMEPLAY.md.
    CHECK(game::landing_score(0.0, 0.0) == 1000);
    CHECK(game::landing_score(200.0 * kFeetPerMinute, -10.0) == 730);
    CHECK(game::landing_score(800.0 * kFeetPerMinute, 60.0) == 0);
    CHECK(game::landing_quality(249.0 * kFeetPerMinute) == "butter-smooth");
    CHECK(game::landing_quality(251.0 * kFeetPerMinute) == "smooth");
    CHECK(game::landing_quality(501.0 * kFeetPerMinute) == "firm");
    CHECK(game::landing_quality(751.0 * kFeetPerMinute) == "hard but safe");
}

TEST_CASE("The worst of wire, sink and line decides the grade of a pass", "[game][rules][carrier]") {
    using game::grade_pass;
    using game::PassGrade;
    CHECK(grade_pass(3, 3.5, 0.5) == PassGrade::kPerfect);
    CHECK(grade_pass(2, 3.5, -0.5) == PassGrade::kOk);
    CHECK(grade_pass(3, 3.5, -2.0) == PassGrade::kOk);
    CHECK(grade_pass(3, 5.0, 0.0) == PassGrade::kOk);
    CHECK(grade_pass(4, 3.5, 0.0) == PassGrade::kFair);
    CHECK(grade_pass(3, 1.5, 0.0) == PassGrade::kFair); // Flared.
    CHECK(grade_pass(3, 3.5, 4.0) == PassGrade::kFair);
    CHECK(grade_pass(1, 3.5, 0.0) == PassGrade::kNoGrade);
    CHECK(grade_pass(3, 7.0, 0.0) == PassGrade::kNoGrade);
    CHECK(grade_pass(3, 3.5, 6.0) == PassGrade::kNoGrade);
    CHECK(grade_pass(0, 3.5, 0.0) == PassGrade::kBolter);
    // In the order of the Navy's points: 5, 4, 3, 2.5 and 2.
    int before = 1001;
    for (const auto grade :
         {PassGrade::kPerfect, PassGrade::kOk, PassGrade::kFair, PassGrade::kBolter, PassGrade::kNoGrade}) {
        CHECK(game::pass_score(grade) < before);
        before = game::pass_score(grade);
    }
}

TEST_CASE("Flying into the ground is a landing or a crash, by how", "[game][rules]") {
    SECTION("gently") {
        auto flight = arriving("f16c", {.height_m = 12.0, .east_m = 4.0});
        fly_to_the_ground(flight);
        REQUIRE_FALSE(flight.crash());
        CHECK(flight.simulation().state().on_ground);
    }
    const auto cause_of = [](const Arrival& arrival) {
        auto flight = arriving("f16c", arrival);
        fly_to_the_ground(flight);
        return flight.crash();
    };
    // Two start just above the ground: higher up, the aircraft drops too fast or straightens itself.
    CHECK((cause_of({.sink_m_s = 9.0}) == CrashCause::kSink));
    CHECK((cause_of({.bank_rad = glm::radians(25.0)}) == CrashCause::kBank));
    CHECK((cause_of({.height_m = 2.0, .pitch_rad = glm::radians(-12.0)}) == CrashCause::kNoseLow));
    CHECK((cause_of({.height_m = 2.0, .heading_rad = glm::radians(30.0)}) == CrashCause::kDrift));
    CHECK((cause_of({.gear = 0.0}) == CrashCause::kGearNotDown));
    CHECK((cause_of({.east_m = 200.0}) == CrashCause::kNotARunway));
}

TEST_CASE("A landing is reported once it follows a flight", "[game][rules]") {
    // High enough to be in the air for three seconds first.
    auto flight = arriving("f16c", {.height_m = 14.0, .speed_m_s = 82.0, .sink_m_s = 0.5, .east_m = -6.0});
    simulation::AircraftControls controls;
    for (int step = 0; step < 60 * 20 && !flight.landing() && !flight.crash(); ++step) {
        flight.step(controls, airfield());
    }
    REQUIRE_FALSE(flight.crash());
    REQUIRE(flight.landing());
    CHECK_THAT(flight.landing()->centreline_offset_m, WithinAbs(-6.0, 1.0));
    CHECK(flight.landing()->score ==
          game::landing_score(flight.landing()->sink_m_s, flight.landing()->centreline_offset_m));
}

TEST_CASE("A wreck stays where it is until the restart", "[game][rules]") {
    auto flight = arriving("f16c", {.sink_m_s = 30.0});
    fly_to_the_ground(flight);
    REQUIRE(flight.crash());
    const auto position = flight.simulation().state().position_ecef_m;
    simulation::AircraftControls full;
    full.throttle = 1.0;
    full.pitch = 1.0;
    for (int step = 0; step < 120; ++step) {
        flight.step(full, airfield());
        for (const auto& state : {flight.simulation().state(), flight.simulation().snapshot().previous}) {
            REQUIRE(state.position_ecef_m == position);
            REQUIRE(state.velocity_ecef_m_s == glm::dvec3(0.0));
            REQUIRE(state.angular_velocity_body_rad_s == glm::dvec3(0.0));
        }
    }
    flight.restart();
    CHECK_FALSE(flight.crash());
    CHECK_FALSE(flight.landing());
    CHECK(glm::length(flight.simulation().state().velocity_ecef_m_s) > 50.0);
}

TEST_CASE("A flight after a restart repeats the first one exactly", "[game][rules]") {
    const auto f16 = configuration("f16c");
    const auto start =
        game::flight_start(game::StartPlace::kRunway, f16, halden(), airfield().frame(), airfield()).value();
    auto flight = game::Flight::create(f16, start, airfield().frame()).value();
    const auto fly = [&flight] {
        simulation::AircraftControls controls;
        for (int step = 0; step < 60 * 25; ++step) {
            controls.throttle = step < 60 * 20 ? 1.0 : 0.3;
            controls.pitch = step > 60 * 12 ? 0.4 : 0.0;
            controls.roll = step > 60 * 16 ? 0.3 : 0.0;
            controls.gear_down = step < 60 * 15;
            flight.step(controls, airfield());
        }
        return flight.simulation().state();
    };
    const auto first = fly();
    flight.restart();
    const auto second = fly();
    CHECK(first.position_ecef_m == second.position_ecef_m);
    CHECK(first.velocity_ecef_m_s == second.velocity_ecef_m_s);
    CHECK(first.ecef_from_body == second.ecef_from_body);
    CHECK(first.angular_velocity_body_rad_s == second.angular_velocity_body_rad_s);
    CHECK(first.fuel_kg == second.fuel_kg);
    CHECK(first.gear_extension == second.gear_extension);
    CHECK_FALSE(first.on_ground); // It flew.
}

TEST_CASE("Rolling down the runway and lifting off is no crash", "[game][rules]") {
    for (const char* id : {"f16c", "f22a", "f18c", "f35a", "f15e", "c172s", "da40ng"}) {
        CAPTURE(id);
        const auto aircraft = configuration(id);
        const auto start =
            game::flight_start(game::StartPlace::kRunway, aircraft, halden(), airfield().frame(), airfield())
                .value();
        auto flight = game::Flight::create(aircraft, start, airfield().frame()).value();
        simulation::AircraftControls controls;
        controls.throttle = 1.0;
        controls.flap_setting = aircraft.flaps.takeoff_setting;
        for (int step = 0; step < 60 * 15; ++step) {
            flight.step(controls, airfield());
            REQUIRE_FALSE(flight.crash());
        }
        CHECK_FALSE(flight.landing());
    }
}

TEST_CASE("The pilot's levers go back with the aircraft", "[game][rules]") {
    const auto f16 = configuration("f16c");
    const auto start =
        game::flight_start(game::StartPlace::kAir, f16, halden(), airfield().frame(), airfield()).value();
    auto pilot = game::ControlSource::create({}, "f16c", "abc", 1, start.levers).value();
    input::InputState keys;
    keys.set_key(input::Key::kEquals, true);
    keys.set_key(input::Key::kG, true);
    for (int step = 0; step < 60; ++step) {
        pilot.next(keys);
        keys.begin_frame();
    }
    CHECK(pilot.may_restart());
    pilot.restart(start.levers);
    const auto controls = pilot.next(input::InputState{});
    CHECK(controls.throttle == start.levers.throttle);
    CHECK(controls.gear_down == start.levers.gear_down);
}

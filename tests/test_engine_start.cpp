#include "aircraft/aircraft_definition.h"
#include "game/cockpit_design.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_readings.h"
#include "game/flight_controls.h"
#include "game/flight_sound.h"
#include "game/flight_start.h"
#include "halden.h"
#include "simulation/aircraft_simulation.h"
#include "simulation/simulation_clock.h"
#include "world/airfield.h"

#include <array>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using input::Key;

namespace {

constexpr std::array<std::string_view, 5> kJets{"f16c", "f22a", "f18c", "f35a", "f15e"};

const simulation::AircraftConfiguration& viper() {
    static const simulation::AircraftConfiguration loaded =
        aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                              "assets/aircraft/f16c/aircraft.cfg")
            .value();
    return loaded;
}

const world::FlatAirfieldSurface& ground() {
    static const world::FlatAirfieldSurface surface({0.0, -2.6, 0.0}, world::RunwayDefinition{});
    return surface;
}

/// The engine off, on the stand.
game::FlightStart cold_start() {
    return game::flight_start(game::StartPlace::kCold, viper(), halden(), ground().frame(), ground()).value();
}

double loudness(double running) {
    game::FlightSound sound(game::FlightSound::Engine::kJet);
    game::SoundState state;
    state.volume = 1.0;
    state.running = running;
    sound.set(state);
    std::vector<float> samples(game::FlightSound::kSampleRate);
    sound.fill(samples); // The first second only follows the change.
    sound.fill(samples);
    double sum = 0.0;
    for (const float sample : samples) {
        sum += static_cast<double>(sample) * static_cast<double>(sample);
    }
    return std::sqrt(sum / static_cast<double>(samples.size()));
}

} // namespace

TEST_CASE("An engine that was off gives power after it has started, and not before", "[simulation][engine]") {
    const game::FlightStart start = cold_start();
    CHECK(start.state.engine_speed == 0.0);
    CHECK_FALSE(start.levers.engine_on);
    simulation::AircraftSimulation flight(viper(), start.state);
    simulation::AircraftControls controls = start.levers;
    controls.brake_left = controls.brake_right = 0.0;
    controls.throttle = 1.0;
    const auto run = [&](double seconds) {
        const auto steps = static_cast<int>(std::lround(seconds * simulation::kStepsPerSecond));
        for (int i = 0; i < steps; ++i) {
            flight.step(controls, {}, ground());
        }
    };
    const double fuel_kg = start.state.fuel_kg;
    run(5.0); // Off: nothing happens, whatever the throttle does.
    CHECK(flight.state().engine_speed == 0.0);
    CHECK(flight.state().fuel_kg == fuel_kg);
    controls.engine_on = true;
    run(29.0);
    CHECK(flight.state().engine_speed > 0.9);
    CHECK(flight.state().engine_speed < 1.0);
    CHECK(flight.state().throttle == 0.0);
    CHECK_THAT(glm::length(flight.state().velocity_ecef_m_s), WithinAbs(0.0, 0.1));
    run(6.0); // 30 s to idle, then it pushes.
    CHECK(flight.state().engine_speed == 1.0);
    CHECK(flight.state().throttle == 1.0);
    CHECK(flight.state().fuel_kg < fuel_kg);
    CHECK(glm::length(flight.state().velocity_ecef_m_s) > 10.0);
    controls.engine_on = false;
    run(1.0);
    CHECK(flight.state().throttle == 0.0);
    run(20.0);
    CHECK(flight.state().engine_speed == 0.0);

    // Without fuel it runs down by itself.
    simulation::AircraftState empty = start.state;
    empty.engine_speed = 1.0;
    empty.fuel_kg = 0.0;
    simulation::AircraftSimulation dry(viper(), empty);
    dry.step({}, {}, ground());
    CHECK(dry.state().engine_speed < 1.0);
}

TEST_CASE("The switches in the cockpit work the engine and the parking brake", "[game][engine]") {
    game::FlightControls controls(1, cold_start().levers);
    input::InputState keys;
    CHECK(controls.parking_brake());
    auto commands = controls.step(keys);
    CHECK(commands.brake_left == 1.0);
    CHECK(commands.brake_right == 1.0);
    CHECK_FALSE(commands.engine_on);
    controls.toggle_engine();
    CHECK(controls.step(keys).engine_on);
    // It lets go a fifth of the way forward; 0.6 of the way takes a second.
    keys.set_key(Key::kEquals, true);
    int steps = 0;
    while (controls.parking_brake() && steps < 100) {
        commands = controls.step(keys);
        ++steps;
    }
    CHECK_THAT(commands.throttle, WithinAbs(0.2, 0.011)); // One step moves it by 0.01.
    CHECK(controls.step(keys).brake_left == 0.0);

    simulation::AircraftState state;
    state.on_ground = true;
    CHECK(game::may_stop_engine(state));
    state.velocity_ecef_m_s = {0.0, 40.0, 0.0};
    CHECK_FALSE(game::may_stop_engine(state));
    state.velocity_ecef_m_s = {};
    state.on_ground = false;
    CHECK_FALSE(game::may_stop_engine(state));

    game::FlightControls flaps(3);
    std::vector<int> settings;
    for (int i = 0; i < 4; ++i) {
        flaps.next_flaps();
        settings.push_back(flaps.step(input::InputState{}).flap_setting);
    }
    CHECK(settings == std::vector{1, 2, 0, 1});
}

TEST_CASE("Every jet has a switch for its engine beside the word that the guide names", "[cockpit][engine]") {
    for (const std::string_view id : kJets) {
        CAPTURE(id);
        const auto& design = game::cockpit_design(id);
        const auto working = game::working_switches(design);
        REQUIRE(working.engine);
        // Every word that is given is on a panel, and no two switches are the same.
        CHECK(working.parking_brake.has_value() == !design.labels.parking_brake.empty());
        CHECK(working.panel_lights.has_value() == !design.labels.panel_lights.empty());
        CHECK(working.flaps.has_value() == !design.labels.flaps.empty());
        std::set<std::size_t> different;
        std::size_t given = 0;
        for (const auto& item : {working.engine, working.parking_brake, working.panel_lights, working.flaps,
                                 game::hook_switch(design)}) {
            if (item) {
                different.insert(*item);
                ++given;
            }
        }
        CHECK(different.size() == given);
    }
    CHECK_FALSE(game::switch_beside(game::f16c_cockpit(), "NO SUCH WORD"));
    CHECK(game::panel_light(0) == 1.0);
    CHECK(game::panel_light(2) == 0.0);
    CHECK(game::panel_light(4) == 1.0);
}

TEST_CASE("Gauges, displays and sound follow the engine", "[cockpit][sound][engine]") {
    simulation::AircraftState state = cold_start().state;
    const auto off = game::cockpit_readings(viper(), state, {});
    CHECK_FALSE(off.powered);
    CHECK(off.engine_rpm_percent == 0.0);
    state.engine_speed = 0.5;
    const auto half = game::cockpit_readings(viper(), state, {});
    CHECK_FALSE(half.powered);
    CHECK(half.engine_rpm_percent > 0.0);
    CHECK(game::sound_state(viper(), state, 1.0).running == 0.5);
    state.engine_speed = 1.0;
    const auto idle = game::cockpit_readings(viper(), state, {});
    CHECK(idle.powered);
    CHECK(idle.engine_rpm_percent > half.engine_rpm_percent);

    CHECK(loudness(0.0) < 0.01 * loudness(1.0));
    CHECK(loudness(0.5) < loudness(1.0));
}

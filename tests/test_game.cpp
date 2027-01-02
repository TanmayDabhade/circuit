#include "aircraft/aircraft_definition.h"
#include "engine/input/input_state.h"
#include "game/axis_response.h"
#include "game/command_line.h"
#include "game/flight_controls.h"
#include "game/flight_step.h"
#include "game/frame_statistics.h"
#include "game/orbit_camera.h"
#include "game/panel.h"
#include "game/settings.h"
#include "world/airfield.h"

#include <catch_amalgamated.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <glm/geometric.hpp>
#include <limits>
#include <optional>
#include <string_view>
#include <vector>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using input::Key;

namespace {

core::Result<game::CommandLine> parse(std::vector<std::string_view> arguments) {
    return game::parse_command_line(arguments);
}

} // namespace

TEST_CASE("Command line options", "[game]") {
    REQUIRE(parse({}));
    CHECK(parse({}).value().view == "chase");
    const auto line = parse({"--headless", "--size", "640x360", "--quality", "low", "--view", "top",
                             "--controls", "1,-0.5,0", "--screenshot", "a b.png"});
    REQUIRE(line);
    CHECK(line.value().headless);
    CHECK(line.value().frames == 10);
    CHECK(line.value().size == glm::uvec2(640, 360));
    CHECK(line.value().quality == rendering::GraphicsQuality::kLow);
    CHECK(line.value().held_controls->roll == -0.5);
    CHECK(line.value().screenshot == "a b.png");
    CHECK(line.value().start == game::StartPlace::kRunway);
    CHECK(parse({"--start", "air"}).value().view == "chase");
    CHECK(parse({"--view", "top", "--start", "air"}).value().view == "top");
}

TEST_CASE("Command line mistakes are reported", "[game]") {
    CHECK_FALSE(parse({"--sise", "1x1"}));
    CHECK_FALSE(parse({"--size", "640"}));
    CHECK_FALSE(parse({"--size", "0x10"}));
    CHECK_FALSE(parse({"--frames", "-1"}));
    CHECK_FALSE(parse({"--frames", "9999999999"}));
    CHECK_FALSE(parse({"--view", "inside"}));
    CHECK_FALSE(parse({"--start", "moon"}));
    CHECK_FALSE(parse({"--controls", "1,2"}));
    CHECK_FALSE(parse({"--screenshot"}));
    CHECK_FALSE(parse({"--replay", "a", "--record", "b"}));
    CHECK_FALSE(parse({"--replay", "a", "--controls", "0,0,0"}));
}

TEST_CASE("Losing focus releases held keys", "[input]") {
    input::InputState input;
    game::FlightControls controls(1);
    input.set_key(Key::kDown, true);
    CHECK(input.pressed(Key::kDown));
    CHECK(controls.step(input).pitch == 1.0);
    input.begin_frame();
    input.set_key(Key::kDown, true); // Key repeat is not a new press.
    CHECK_FALSE(input.pressed(Key::kDown));
    CHECK(input.down(Key::kDown));
    input.release_all();
    CHECK(controls.step(input).pitch == 0.0);
}

TEST_CASE("Throttle key moves a lever that stays where it is left", "[input]") {
    input::InputState input;
    game::FlightControls controls(1);
    CHECK(controls.step(input).throttle == 0.0);
    input.set_key(Key::kEquals, true);
    for (int step = 0; step < 59; ++step) {
        controls.step(input);
    }
    // 0.6 of the travel in one second. The tolerance covers rounding in 60 additions.
    CHECK_THAT(controls.step(input).throttle, WithinAbs(0.6, 1e-12));
    input.release_all(); // As when the window loses focus.
    CHECK_THAT(controls.step(input).throttle, WithinAbs(0.6, 1e-12));
    input.set_key(Key::kEquals, true);
    for (int step = 0; step < 60; ++step) {
        controls.step(input);
    }
    CHECK(controls.step(input).throttle == 1.0);
    input.release_all();
    input.set_key(Key::kMinus, true);
    for (int step = 0; step < 120; ++step) {
        controls.step(input);
    }
    CHECK(controls.step(input).throttle == 0.0);
}

TEST_CASE("Flap and gear keys act once per press", "[input]") {
    input::InputState input;
    game::FlightControls controls(3);
    const auto press = [&](Key key) {
        input.begin_frame();
        input.set_key(key, true);
        controls.step(input);
        input.begin_frame(); // The key is still held in the next step.
        controls.step(input);
        input.set_key(key, false);
    };
    CHECK(controls.step(input).flap_setting == 0);
    CHECK(controls.step(input).gear_down);
    press(Key::kRightBracket);
    CHECK(controls.step(input).flap_setting == 1);
    press(Key::kRightBracket);
    press(Key::kRightBracket); // Past the last setting; one press up must still raise the flaps.
    CHECK(controls.step(input).flap_setting == 2);
    press(Key::kLeftBracket);
    CHECK(controls.step(input).flap_setting == 1);
    press(Key::kLeftBracket);
    press(Key::kLeftBracket);
    CHECK(controls.step(input).flap_setting == 0);
    press(Key::kG);
    CHECK_FALSE(controls.step(input).gear_down);
    press(Key::kG);
    CHECK(controls.step(input).gear_down);
}

TEST_CASE("Brake keys work together and on each side", "[input]") {
    const auto brakes = [](Key key) {
        input::InputState input;
        input.set_key(key, true);
        const auto controls = game::FlightControls(1).step(input);
        return glm::dvec2(controls.brake_left, controls.brake_right);
    };
    CHECK(brakes(Key::kB) == glm::dvec2(1.0, 1.0));
    CHECK(brakes(Key::kComma) == glm::dvec2(1.0, 0.0));
    CHECK(brakes(Key::kPeriod) == glm::dvec2(0.0, 1.0));
    CHECK(brakes(Key::kG) == glm::dvec2(0.0, 0.0));
}

TEST_CASE("The stick response has a dead zone, no jump, and stops at full deflection", "[input]") {
    CHECK(game::axis_response(0.0) == 0.0);
    CHECK(game::axis_response(0.079) == 0.0);
    CHECK(game::axis_response(-0.079) == 0.0);
    CHECK(game::axis_response(0.081) < 0.001); // Starts from zero, not from 0.08.
    CHECK(game::axis_response(1.0) == 1.0);
    CHECK(game::axis_response(-1.0) == -1.0);
    CHECK(game::axis_response(7.0) == 1.0);
    CHECK(game::axis_response(std::numeric_limits<double>::quiet_NaN()) == 0.0);
    // Dead zone 0, half cubic: 0.5 * 0.5 + 0.5 * 0.125.
    CHECK_THAT(game::axis_response(0.5, 0.0, 0.5), WithinAbs(0.3125, 1e-12));
    double before = -1.0;
    for (int i = -100; i <= 100; ++i) {
        const double now = game::axis_response(i / 100.0);
        CHECK(now >= before);
        CHECK(now == -game::axis_response(-i / 100.0));
        before = now;
    }
}

TEST_CASE("Keys and sticks together never command more than full deflection", "[input]") {
    input::InputState input;
    input.set_key(Key::kDown, true);
    input.set_axis(input::Axis::kLeftY, 1.0F);
    input.set_axis(input::Axis::kLeftX, -3.0F); // A faulty device.
    game::FlightControls controls(1);
    CHECK(controls.step(input).pitch == 1.0);
    CHECK(controls.step(input).roll == -1.0);
    input.release_all();
    CHECK(controls.step(input).pitch == 0.0);
    CHECK(controls.step(input).roll == 0.0);
}

TEST_CASE("Triggers and a lever move the throttle, and a resting lever lets go", "[input]") {
    game::FlightControls controls(1);
    input::InputState input;
    input.set_axis(input::Axis::kRightTrigger, 1.0F);
    for (int step = 0; step < 60; ++step) {
        controls.step(input);
        input.begin_frame();
    }
    input.set_axis(input::Axis::kRightTrigger, 0.0F);
    CHECK_THAT(controls.step(input).throttle, WithinAbs(0.6, 1e-12)); // As with the key.

    input.begin_frame();
    input.set_axis(input::Axis::kLever, 0.25F);
    CHECK(controls.step(input).throttle == 0.25);
    input.begin_frame();
    input.set_key(Key::kEquals, true);
    CHECK_THAT(controls.step(input).throttle, WithinAbs(0.26, 1e-12)); // The key works while the lever rests.
}

TEST_CASE("The time of day is a 24-hour clock", "[game]") {
    const auto parse = [](std::string_view time) {
        const std::string_view arguments[] = {"--time", time};
        return game::parse_command_line(arguments);
    };
    CHECK(game::parse_command_line({}).value().local_time == std::chrono::minutes(15 * 60 + 10));
    CHECK(parse("00:00").value().local_time == std::chrono::minutes(0));
    CHECK(parse("23:59").value().local_time == std::chrono::minutes(23 * 60 + 59));
    for (const std::string_view wrong : {"24:00", "12:60", "9:30", "1230", "-1:00", "12:3a", ""}) {
        CAPTURE(wrong);
        CHECK_FALSE(parse(wrong));
    }
}

TEST_CASE("Help lists the keys of every flight control", "[game]") {
    const std::string_view help = game::command_line_help();
    for (const std::string_view control : {"Stick", "Roll", "pedal", "Throttle", "Flaps", "Gear", "brake"}) {
        CAPTURE(control);
        CHECK(help.find(control) != std::string_view::npos);
    }
}

TEST_CASE("The aircraft flies in the air of its own height", "[game]") {
    const auto configuration = aircraft::load_aircraft_configuration(
        std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/aircraft/f16c/aircraft.cfg");
    REQUIRE(configuration);
    // Keep the deployed tires clear of the runway even at the 1 m atmospheric sample.
    const world::FlatAirfieldSurface ground({0.0, 0.0, -10.0}, world::RunwayDefinition{});
    // Level with the nose along the flight path, so the load factor is lift alone and proportional to
    // density.
    const auto load_factor = [&](double height_m) {
        const simulation::GeodeticPosition position{0.0, 0.0, height_m};
        const simulation::LocalFrame frame(position);
        simulation::AircraftState state;
        state.position_ecef_m = simulation::ecef_from_geodetic(position);
        state.ecef_from_body = frame.ecef_from_local() * simulation::local_from_body(0.0, 0.0, 0.0);
        state.velocity_ecef_m_s = frame.vector_to_ecef({0.0, 0.0, -200.0});
        state.fuel_kg = 1000.0;
        simulation::AircraftSimulation aircraft(configuration.value(), state);
        game::step_in_standard_air(aircraft, {}, ground);
        return aircraft.state().load_factor;
    };
    // ISO 2533: 0.73643 kg/m3 at 5 km and 1.2250 at 1 m above sea level, where rounding of the table and the
    // first metre (0.0001) both stay within the 0.1% of the atmosphere's own test.
    const double sea_level = load_factor(1.0);
    REQUIRE(sea_level > 0.1);
    CHECK_THAT(load_factor(5000.0) / sea_level, WithinAbs(0.73643 / 1.2250, 0.0006));
}

TEST_CASE("Orbit camera looks at the subject and stays above ground", "[camera]") {
    const glm::dvec3 subject(3.0, 1.6, -40.0);
    game::OrbitCamera camera(subject);
    camera.select_view("left");
    CHECK(camera.position().x < subject.x - 15.0); // The aircraft faces north, so its left is west.
    const glm::dvec4 seen = glm::inverse(camera.view().render_from_camera) * glm::dvec4(subject, 1.0);
    CHECK_THAT(seen.x, WithinAbs(0.0, 1e-9));
    CHECK_THAT(seen.y, WithinAbs(0.0, 1e-9));
    CHECK(seen.z < -15.0);

    input::InputState drag;
    drag.set_orbit_button(true);
    drag.add_mouse_motion({0.0F, -10000.0F});
    camera.update(drag, 0.016);
    CHECK(camera.position().y > 0.39);
}

TEST_CASE("Settings are created, read back and validated", "[game]") {
    const auto path = std::filesystem::temp_directory_path() / "circuit_test_settings.cfg";
    std::filesystem::remove(path);
    CHECK(game::load_settings(path));
    CHECK(std::filesystem::exists(path));
    REQUIRE(game::load_settings(path));
    CHECK(game::load_settings(path).value().window_size == glm::uvec2(1280, 800));
    std::ofstream(path) << "window.width = 1\nwindow.height = 1\nwindow.fullscreen = false\n"
                           "graphics.quality = low\n";
    CHECK_FALSE(game::load_settings(path));

    const std::string old =
        "window.width = 800\nwindow.height = 600\nwindow.fullscreen = false\ngraphics.quality = low\n";
    std::ofstream(path) << old; // From before there was sound.
    CHECK(game::load_settings(path).value().volume == 0.7);
    std::ofstream(path) << old << "sound.volume = 0\n";
    CHECK(game::load_settings(path).value().volume == 0.0);
    std::ofstream(path) << old << "sound.volume = 1.5\n";
    CHECK_FALSE(game::load_settings(path));
    std::filesystem::remove(path);
}

TEST_CASE("Saved settings come back, and a failure keeps the old file", "[game]") {
    const auto folder = std::filesystem::temp_directory_path() / "circuit_test_saved_settings";
    std::filesystem::remove_all(folder);
    const auto path = folder / "settings.cfg";
    game::Settings settings;
    CHECK_FALSE(game::save_settings(settings, path)); // There is no such folder.
    std::filesystem::create_directory(folder);
    settings.window_size = {1920, 1080};
    settings.fullscreen = true;
    settings.quality = rendering::GraphicsQuality::kHigh;
    settings.volume = 0.3;
    settings.head_tracking_gain = 2.0;
    settings.microphone = "Kim\xE2\x80\x99s AirPods (2)";
    settings.tinted_visor = true;
    settings.clouds = game::CloudCover::kFew;
    settings.wind = game::WindStrength::kStrong;
    REQUIRE(game::save_settings(settings, path));
    CHECK(game::load_settings(path).value() == settings);

    // Where the new file would be written there is a folder, so that writing fails.
    std::filesystem::create_directories(folder / "settings.cfg.new" / "full");
    CHECK_FALSE(game::save_settings(game::Settings{}, path));
    CHECK(game::load_settings(path).value() == settings);
    std::filesystem::remove_all(folder);
}

TEST_CASE("Options that choose a flight skip the menu", "[game]") {
    const auto skips = [](std::vector<std::string_view> arguments) {
        return game::parse_command_line(arguments).value().skip_menu;
    };
    CHECK_FALSE(skips({}));
    CHECK_FALSE(skips({"--quality", "low", "--size", "800x600"}));
    CHECK(skips({"--start", "air"}));
    CHECK(skips({"--frames", "3"}));
}

TEST_CASE("Frame statistics report once per second", "[game]") {
    game::FrameStatistics statistics;
    std::optional<game::FrameStatistics::Summary> summary;
    int frames = 0;
    while (!summary) {
        summary = statistics.add(std::chrono::milliseconds(++frames == 10 ? 50 : 20));
    }
    CHECK_THAT(summary->worst_ms, WithinAbs(50.0, 1e-9));
    CHECK(summary->frames_per_second > 45.0);
}

TEST_CASE("Keyboard back stick lifts both jets off the runway under power", "[game][takeoff]") {
    for (const char* id : {"f16c", "f18c"}) {
        CAPTURE(id);
        const auto loaded = aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                                  "assets/aircraft" / id / "aircraft.cfg");
        REQUIRE(loaded);
        const auto& config = loaded.value();
        const simulation::GeodeticPosition origin{0, 0, 0};
        const world::FlatAirfieldSurface ground(origin, world::RunwayDefinition{});
        const auto parked = simulation::parked_state(config, origin, 0, ground);
        simulation::AircraftSimulation sim(config, parked);
        game::FlightControls controls(static_cast<int>(config.flaps.settings.size()));
        input::InputState keys;
        keys.set_key(Key::kDown, true);
        keys.set_key(Key::kEquals, true);
        int liftoff = 0;
        bool nose_up = false;
        for (int tick = 1; tick <= 1200; ++tick) {
            game::step_in_standard_air(sim, controls.step(keys), ground);
            const auto& s = sim.state();
            if (tick == 60) {
                REQUIRE(s.on_ground);
                CHECK(s.wheels[0].normal_n > 0);
            }
            if (s.on_ground && s.wheels[0].normal_n == 0 && s.wheels[1].normal_n > 0)
                nose_up = true;
            if (!s.on_ground && !liftoff) {
                REQUIRE(nose_up);
                liftoff = tick;
                keys.set_key(Key::kDown, false);
                // N03: no velocity reset. Even 3 g changes speed by less than 0.5 m/s at 60 Hz.
                CHECK(glm::distance(s.velocity_ecef_m_s, sim.snapshot().previous.velocity_ecef_m_s) < 0.5);
            }
            if (liftoff) {
                REQUIRE_FALSE(s.on_ground);
                if (tick == liftoff + 120) {
                    // Clear the initial resting height by more than one metre with the stick released.
                    CHECK(s.position_ecef_m.x > parked.position_ecef_m.x + 1);
                    CHECK(s.velocity_ecef_m_s.x > 0);
                    break;
                }
            }
        }
        REQUIRE(liftoff > 0);
        REQUIRE(liftoff <= 1080);
    }
}

TEST_CASE("Flight panel reads true heading, attitude and local rates from the displayed state",
          "[game][panel]") {
    const simulation::GeodeticPosition p{0.8, -1.1, 304.8};
    const simulation::LocalFrame frame(p);
    simulation::AircraftState s;
    s.position_ecef_m = simulation::ecef_from_geodetic(p);
    s.ecef_from_body = frame.ecef_from_local() * simulation::local_from_body(glm::radians(90.), 0.1, -0.2);
    s.velocity_ecef_m_s = frame.vector_to_ecef({0, 5.08, 0});
    const auto d = game::instruments(s);
    CHECK(d.heading_deg == 90);
    CHECK_THAT(d.speed_kt, WithinAbs(0, 1e-9));
    // Double precision round trip at Earth radius, with a microfoot altitude budget.
    CHECK_THAT(d.altitude_ft, WithinAbs(1000, 1e-6));
    CHECK_THAT(d.climb_fpm, WithinAbs(1000, 1e-9));
    CHECK_THAT(d.pitch_rad, WithinAbs(0.1, 1e-12));
    CHECK_THAT(d.bank_rad, WithinAbs(-0.2, 1e-12));
    const auto image = game::instrument_panel(s);
    CHECK(image.rgba.size() == 640 * 208 * 4);
    s.throttle = 1;
    CHECK(game::instrument_panel(s).rgba != image.rgba);
}

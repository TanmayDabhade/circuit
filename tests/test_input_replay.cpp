#include "aircraft/aircraft_definition.h"
#include "engine/core/fixed_step_scheduler.h"
#include "engine/input/input_state.h"
#include "game/control_recording.h"
#include "game/control_source.h"
#include "game/flight_controls.h"
#include "game/flight_step.h"
#include "game/step_input.h"
#include "simulation/geodesy.h"
#include "world/airfield.h"

#include <array>
#include <bit>
#include <catch_amalgamated.hpp>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

using namespace circuit;
using namespace std::chrono_literals;
using input::Key;
using simulation::AircraftControls;
using std::chrono::nanoseconds;

namespace {

/// Every bit of every command.
std::array<std::uint64_t, 11> bits(const AircraftControls& c) {
    return {std::bit_cast<std::uint64_t>(c.pitch),
            std::bit_cast<std::uint64_t>(c.roll),
            std::bit_cast<std::uint64_t>(c.yaw),
            std::bit_cast<std::uint64_t>(c.throttle),
            std::bit_cast<std::uint64_t>(c.brake_left),
            std::bit_cast<std::uint64_t>(c.brake_right),
            static_cast<std::uint64_t>(c.flap_setting),
            c.gear_down ? 1U : 0U,
            c.speed_brake ? 1U : 0U,
            c.hook_down ? 1U : 0U,
            c.engine_on ? 1U : 0U};
}

std::array<std::uint64_t, 24> bits(const simulation::AircraftState& s) {
    std::array<std::uint64_t, 24> result{};
    std::size_t next = 0;
    for (const double value : {s.position_ecef_m.x,
                               s.position_ecef_m.y,
                               s.position_ecef_m.z,
                               s.velocity_ecef_m_s.x,
                               s.velocity_ecef_m_s.y,
                               s.velocity_ecef_m_s.z,
                               s.ecef_from_body.w,
                               s.ecef_from_body.x,
                               s.ecef_from_body.y,
                               s.ecef_from_body.z,
                               s.angular_velocity_body_rad_s.x,
                               s.angular_velocity_body_rad_s.y,
                               s.angular_velocity_body_rad_s.z,
                               s.fuel_kg,
                               s.elevator,
                               s.aileron,
                               s.rudder,
                               s.throttle,
                               s.gear_extension,
                               s.trailing_edge_flap_rad,
                               s.leading_edge_flap_rad,
                               s.angle_of_attack_rad,
                               s.sideslip_rad,
                               s.load_factor}) {
        result.at(next++) = std::bit_cast<std::uint64_t>(value);
    }
    return result;
}

/// Seeded presses and releases of every flight key. The seed is arbitrary but fixed.
std::vector<input::KeyChange> random_keys(nanoseconds duration) {
    constexpr std::array kKeys = {
        Key::kUp,    Key::kDown, Key::kLeft,        Key::kRight,        Key::kZ, Key::kX,     Key::kEquals,
        Key::kMinus, Key::kG,    Key::kLeftBracket, Key::kRightBracket, Key::kB, Key::kComma, Key::kPeriod};
    std::mt19937_64 random(20261230); // NOLINT: repeatable on purpose.
    std::array<bool, kKeys.size()> down{};
    std::vector<input::KeyChange> changes;
    for (nanoseconds time{0}; time < duration; time += nanoseconds(1 + random() % 120'000'000)) {
        const std::size_t key = random() % kKeys.size();
        down.at(key) = !down.at(key);
        changes.push_back({time, kKeys.at(key), down.at(key)});
    }
    return changes;
}

/// Runs the application's loop on a made-up clock. `frame_end(n)` is when frame n reads the keyboard.
template <typename FrameEnd>
std::vector<AircraftControls> fly(const std::vector<input::KeyChange>& keys, nanoseconds duration,
                                  FrameEnd frame_end) {
    core::FixedStepScheduler scheduler(60);
    input::InputState window;
    game::StepInput step_input;
    game::FlightControls controls(4);
    std::vector<AircraftControls> commands;
    auto key = keys.begin();
    nanoseconds previous{0};
    for (int n = 1; previous < duration; ++n) {
        const nanoseconds now = std::min<nanoseconds>(frame_end(n), duration);
        window.begin_frame();
        for (; key != keys.end() && key->time <= now; ++key) {
            window.set_key(key->key, key->down, key->time);
        }
        step_input.queue(window);
        const auto frame = scheduler.advance(now - previous);
        previous = now;
        for (int step = 0; step < frame.steps; ++step) {
            commands.push_back(controls.step(step_input.advance_to(now - scheduler.step_age(frame, step))));
        }
    }
    return commands;
}

nanoseconds at_rate(int n, int frames_per_second) {
    return nanoseconds(n * 1'000'000'000LL / frames_per_second);
}

void check_same(const std::vector<AircraftControls>& a, const std::vector<AircraftControls>& b) {
    REQUIRE(a.size() == b.size());
    for (std::size_t step = 0; step < a.size(); ++step) {
        CAPTURE(step);
        REQUIRE(bits(a[step]) == bits(b[step]));
    }
}

} // namespace

TEST_CASE("Step ends are the same moments however frames divide the time", "[core][scheduler]") {
    for (const int rate : {24, 60, 144}) {
        CAPTURE(rate);
        core::FixedStepScheduler scheduler(60);
        nanoseconds previous{0};
        std::int64_t steps = 0;
        for (int n = 1; n <= 10 * rate; ++n) {
            const nanoseconds now = at_rate(n, rate);
            const auto frame = scheduler.advance(now - previous);
            previous = now;
            for (int step = 0; step < frame.steps; ++step) {
                ++steps;
                REQUIRE(now - scheduler.step_age(frame, step) == nanoseconds(steps * 1'000'000'000 / 60));
            }
        }
        CHECK(steps == 600);
    }
}

TEST_CASE("A key change reaches the step in which it happened", "[input]") {
    // 255 ms lies in the sixteenth step (250 to 266.7 ms), 405 ms in the twenty-fifth (400 to 416.7 ms).
    const std::vector<input::KeyChange> keys = {{255ms, Key::kDown, true}, {405ms, Key::kDown, false}};
    const auto commands = fly(keys, 1s, [](int n) { return n * 100ms; }); // Ten frames per second.
    REQUIRE(commands.size() == 60);
    for (std::size_t step = 0; step < commands.size(); ++step) {
        CAPTURE(step);
        CHECK(commands[step].pitch == (step >= 15 && step < 24 ? 1.0 : 0.0));
    }
}

TEST_CASE("The same key times give the same commands at any frame rate", "[input]") {
    constexpr nanoseconds kDuration = 30s;
    const auto keys = random_keys(kDuration);
    const auto at_60 = fly(keys, kDuration, [](int n) { return at_rate(n, 60); });
    REQUIRE(at_60.size() == 1800);
    check_same(fly(keys, kDuration, [](int n) { return at_rate(n, 30); }), at_60);
    check_same(fly(keys, kDuration, [](int n) { return at_rate(n, 144); }), at_60);
    // Frame 300 at 60 fps, and all after it, come 100 ms late.
    check_same(fly(keys, kDuration, [](int n) { return at_rate(n, 60) + (n >= 300 ? 100ms : 0ms); }), at_60);
}

TEST_CASE("A key tapped between two steps still counts", "[input]") {
    const std::vector<input::KeyChange> tap = {{101ms, Key::kG, true}, {103ms, Key::kG, false}};
    const auto commands = fly(tap, 1s, [](int n) { return at_rate(n, 60); });
    CHECK(commands.front().gear_down);
    CHECK_FALSE(commands.back().gear_down);
}

TEST_CASE("Stick positions reach the step in which they were reported", "[input]") {
    input::InputState window;
    window.set_axis(input::Axis::kLeftY, 1.0F, 20ms);
    window.set_axis(input::Axis::kLeftY, -1.0F, 40ms);
    game::StepInput step_input;
    step_input.queue(window);
    game::FlightControls controls(1);
    CHECK(controls.step(step_input.advance_to(17ms)).pitch == 0.0);
    CHECK(controls.step(step_input.advance_to(33ms)).pitch == 1.0);
    CHECK(controls.step(step_input.advance_to(50ms)).pitch == -1.0);
}

TEST_CASE("One minute of flight replays bit for bit from its file", "[game][replay]") {
    const auto configuration = aircraft::load_aircraft_configuration(
        std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/aircraft/f16c/aircraft.cfg");
    REQUIRE(configuration);
    const world::FlatAirfieldSurface ground({0.0, 0.0, 0.0}, world::RunwayDefinition{});
    const simulation::GeodeticPosition position{0.0, 0.0, 9000.0};
    const simulation::LocalFrame frame(position);
    simulation::AircraftState start;
    start.position_ecef_m = simulation::ecef_from_geodetic(position);
    start.ecef_from_body = frame.ecef_from_local() * simulation::local_from_body(0.3, 0.0, 0.0);
    start.velocity_ecef_m_s = frame.vector_to_ecef({0.0, 0.0, -220.0});
    start.fuel_kg = 2000.0;

    const auto file = std::filesystem::temp_directory_path() / "circuit_test_replay.txt";
    game::CommandLine record;
    record.record = file;
    auto pilot = game::ControlSource::create(record, "f16c", "abc", 1, {});
    REQUIRE(pilot);
    simulation::AircraftSimulation flown(configuration.value(), start);
    std::vector<std::array<std::uint64_t, 24>> states;
    game::StepInput step_input;
    input::InputState window;
    for (const input::KeyChange& change : random_keys(60s)) {
        window.set_key(change.key, change.down, change.time);
    }
    step_input.queue(window);
    for (int step = 1; step <= 3600; ++step) {
        const auto& keys = step_input.advance_to(nanoseconds(step * 1'000'000'000LL / 60));
        game::step_in_standard_air(flown, pilot.value().next(keys), ground);
        states.push_back(bits(flown.state()));
    }
    REQUIRE(pilot.value().finish());
    CHECK(states.front() != states.back());

    game::CommandLine replay;
    replay.replay = file;
    auto again = game::ControlSource::create(replay, "f16c", "abc", 1, {});
    REQUIRE(again);
    simulation::AircraftSimulation repeated(configuration.value(), start);
    for (std::size_t step = 0; step < states.size(); ++step) {
        CAPTURE(step);
        game::step_in_standard_air(repeated, again.value().next(input::InputState{}), ground);
        REQUIRE(bits(repeated.state()) == states[step]);
    }

    CHECK_FALSE(game::ControlSource::create(replay, "c172s", "abc", 1, {}));
    CHECK_FALSE(game::ControlSource::create(replay, "f16c", "abd", 1, {})); // The aircraft's data changed.
    std::filesystem::remove(file);
    CHECK_FALSE(game::ControlSource::create(replay, "f16c", "abc", 1, {}));
}

TEST_CASE("A recording that cannot be written fails before the flight", "[game][replay]") {
    game::CommandLine record;
    record.record = std::filesystem::temp_directory_path() / "circuit_no_such_folder" / "flight.txt";
    CHECK_FALSE(game::ControlSource::create(record, "f16c", "abc", 1, {}));
}

TEST_CASE("Recording files keep every bit and reject damage", "[game][replay]") {
    game::ControlRecording recording("f16c", "abc", "air");
    AircraftControls controls;
    controls.pitch = -0.1;
    controls.roll = -0.0;
    controls.throttle = 1.0 / 3.0;
    recording.add(controls);
    recording.add(controls);
    controls.roll = 0.0; // Another bit pattern of zero.
    controls.gear_down = false;
    controls.hook_down = true;
    controls.engine_on = false;
    recording.add(controls);
    const std::string text = recording.to_text();
    const auto read = game::ControlRecording::from_text(text, "test");
    REQUIRE(read);
    CHECK(read.value().steps() == 3);
    for (const std::uint64_t step : {0U, 1U, 2U, 3U}) {
        CAPTURE(step);
        CHECK(bits(read.value().at(step)) == bits(recording.at(step)));
    }

    const auto rejects = [&](const std::string& from, const std::string& to) {
        std::string damaged = text;
        const auto place = damaged.find(from);
        REQUIRE(place != std::string::npos);
        damaged.replace(place, from.size(), to);
        const auto result = game::ControlRecording::from_text(damaged, "test");
        REQUIRE_FALSE(result);
        CHECK(result.error().message.starts_with("test, line "));
    };
    rejects("circuit-controls 4", "circuit-controls 3");
    rejects("circuit-controls", "something-else");
    rejects("contract ", "contract 9");
    rejects("start air\n", "");
    rejects("end 3\n", "");
    rejects("end 3", "end 2");
    rejects("end 3\n", "end 3\n3 0 0 0 0 0 0 0 1 0 0 1\n");
    rejects("-0.1", "-1.1");
    rejects("-0.1", "nan");
    rejects("\n0 ", "\n1 ");
    rejects("\n2 ", "\n0 ");
    CHECK_FALSE(game::ControlRecording::from_text("", "test"));
}

TEST_CASE("After a pause no key sticks and a moved lever counts", "[input]") {
    using namespace std::chrono_literals;
    game::StepInput step_input;
    input::InputState window;
    window.set_key(input::Key::kUp, true, 1ms);
    window.set_axis(input::Axis::kLever, 0.2F, 1ms);
    step_input.queue(window);
    CHECK(step_input.advance_to(2ms).down(input::Key::kUp));

    // During the pause the key goes up and the lever moves, and nobody passes that on.
    window.begin_frame();
    window.set_key(input::Key::kUp, false, 3ms);
    window.set_axis(input::Axis::kLever, 0.9F, 3ms);
    step_input.resume(window);
    const input::InputState& now = step_input.advance_to(4ms);
    CHECK_FALSE(now.down(input::Key::kUp));
    CHECK(now.axis(input::Axis::kLever) == 0.9F);
    CHECK(now.axis_moved(input::Axis::kLever));
}

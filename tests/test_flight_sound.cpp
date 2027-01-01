#include "aircraft/aircraft_definition.h"
#include "game/flight_sound.h"

#include <algorithm>
#include <atomic>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <new>
#include <numbers>
#include <thread>
#include <vector>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using game::FlightSound;
using game::SoundState;

namespace {

thread_local int allocations = 0;

std::vector<float> play(FlightSound& sound, double seconds) {
    std::vector<float> samples(static_cast<std::size_t>(seconds * FlightSound::kSampleRate));
    sound.fill(samples);
    return samples;
}

double loudness(std::span<const float> samples) {
    double sum = 0.0;
    for (const float sample : samples) {
        sum += static_cast<double>(sample) * static_cast<double>(sample);
    }
    return std::sqrt(sum / static_cast<double>(samples.size()));
}

/// Strength of one frequency (Goertzel's algorithm).
double strength(std::span<const float> samples, double frequency_hz) {
    const double k = 2.0 * std::cos(2.0 * std::numbers::pi * frequency_hz / FlightSound::kSampleRate);
    double a = 0.0;
    double b = 0.0;
    for (const float sample : samples) {
        const double next = static_cast<double>(sample) + k * a - b;
        b = a;
        a = next;
    }
    return std::sqrt(std::max(a * a + b * b - k * a * b, 0.0)) / static_cast<double>(samples.size());
}

float largest_step(std::span<const float> samples) {
    float largest = 0.0F;
    for (std::size_t i = 1; i < samples.size(); ++i) {
        largest = std::max(largest, std::abs(samples[i] - samples[i - 1]));
    }
    return largest;
}

constexpr SoundState kIdle{0.0, 0.0, 0.0, 0.0, 1.0};

} // namespace

// Replaces the program's allocation for all tests, only to count. Sanitizers still see malloc and free.
void* operator new(std::size_t size) {
    ++allocations;
    if (void* memory = std::malloc(size > 0 ? size : 1)) { // NOLINT(cppcoreguidelines-no-malloc)
        return memory;
    }
    throw std::bad_alloc();
}
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    ++allocations;
    return std::malloc(size > 0 ? size : 1); // NOLINT(cppcoreguidelines-no-malloc)
}
void operator delete(void* memory) noexcept {
    std::free(memory);
} // NOLINT(cppcoreguidelines-no-malloc)
void operator delete(void* memory, std::size_t) noexcept {
    std::free(memory);
} // NOLINT(cppcoreguidelines-no-malloc)

TEST_CASE("No change of the controls clicks", "[game][sound]") {
    // A click is a step that the sound does not have by itself, before or after the change, or an offset at
    // the very moment. The latter is seen against the same sound without the change: 0.002 of full scale is
    // 54 dB below it.
    const SoundState changes[] = {
        {1.0, 1.0, 0.0, 0.0, 1.0},   {1.0, 0.0, 0.0, 0.0, 1.0}, {0.0, 0.0, 300.0, 0.0, 1.0},
        {0.0, 0.0, 70.0, 70.0, 1.0}, {0.0, 0.0, 0.0, 0.0, 0.0}, {0.0, 0.0, 0.0, 0.0, 1.0, 1.0},
    };
    for (const auto engine : {FlightSound::Engine::kJet, FlightSound::Engine::kPiston}) {
        for (const SoundState& change : changes) {
            for (const bool backwards : {false, true}) {
                CAPTURE(static_cast<int>(engine), change.engine, change.airspeed_m_s, backwards);
                const SoundState before = backwards ? change : kIdle;
                const SoundState after = backwards ? kIdle : change;
                FlightSound steady(engine);
                FlightSound changed(engine);
                FlightSound later(engine);
                steady.set(before);
                changed.set(before);
                later.set(after);
                play(steady, 6.0);
                const auto lead = play(changed, 6.0);
                play(later, 6.0);
                changed.set(after);
                const auto a = play(steady, 1.0);
                const auto b = play(changed, 1.0);
                CHECK(std::abs(b.front() - a.front()) < 0.002F);
                const float natural = std::max(largest_step(a), largest_step(play(later, 1.0)));
                CHECK(largest_step(b) < 1.2F * natural);
                CHECK(std::abs(b.front() - lead.back()) < 1.2F * natural);
            }
        }
    }
}

TEST_CASE("Sound is continuous from one buffer to the next", "[game][sound]") {
    FlightSound whole(FlightSound::Engine::kPiston);
    FlightSound pieces(FlightSound::Engine::kPiston);
    whole.set({0.7, 0.0, 50.0, 0.0, 1.0});
    pieces.set({0.7, 0.0, 50.0, 0.0, 1.0});
    const auto expected = play(whole, 0.5);
    std::vector<float> actual(expected.size());
    for (std::size_t at = 0; at < actual.size();) {
        const std::size_t count = std::min<std::size_t>(1 + at % 700, actual.size() - at);
        pieces.fill(std::span(actual).subspan(at, count));
        at += count;
    }
    CHECK(actual == expected);
}

TEST_CASE("Filling a buffer does not allocate", "[game][sound]") {
    FlightSound sound(FlightSound::Engine::kJet);
    std::vector<float> samples(4096);
    const int before = allocations;
    CHECK(before > 0); // The counter counts.
    sound.set({1.0, 1.0, 200.0, 50.0, 1.0});
    sound.fill(samples);
    const int after = allocations;
    CHECK(after == before);
}

TEST_CASE("Samples stay within range whatever is asked", "[game][sound]") {
    constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
    constexpr double kInfinity = std::numeric_limits<double>::infinity();
    for (const auto engine : {FlightSound::Engine::kJet, FlightSound::Engine::kPiston}) {
        FlightSound sound(engine);
        for (const SoundState& state :
             {SoundState{1.0, 1.0, 400.0, 100.0, 1.0}, SoundState{kNan, kNan, kNan, kNan, 1.0},
              SoundState{kInfinity, -5.0, 1e9, -1e9, 50.0}}) {
            sound.set(state);
            for (const float sample : play(sound, 1.0)) {
                REQUIRE(std::abs(sample) < 1.0F); // Also refuses NaN.
            }
        }
        sound.set({1.0, 1.0, 100.0, 0.0, 0.0});
        play(sound, 2.0);
        CHECK(loudness(play(sound, 0.1)) < 1e-6);
    }
}

TEST_CASE("More power, speed and rolling are louder", "[game][sound]") {
    const auto level = [](FlightSound::Engine engine, const SoundState& state) {
        FlightSound sound(engine);
        sound.set(state);
        play(sound, 6.0); // Until everything has settled.
        return loudness(play(sound, 1.0));
    };
    for (const auto engine : {FlightSound::Engine::kJet, FlightSound::Engine::kPiston}) {
        const double idle = level(engine, kIdle);
        CHECK(idle > 0.01);
        CHECK(level(engine, {1.0, 0.0, 0.0, 0.0, 1.0}) > 1.5 * idle);
        CHECK(level(engine, {0.0, 0.0, 250.0, 0.0, 1.0}) > 1.1 * idle);
        CHECK(level(engine, {0.0, 0.0, 0.0, 60.0, 1.0}) > idle);
        CHECK(level(engine, {0.0, 0.0, 0.0, 0.0, 0.5}) < 0.7 * idle);
    }
    CHECK(level(FlightSound::Engine::kJet, {1.0, 1.0, 0.0, 0.0, 1.0}) >
          1.2 * level(FlightSound::Engine::kJet, {1.0, 0.0, 0.0, 0.0, 1.0}));
}

TEST_CASE("A piston engine beats twice per turn", "[game][sound]") {
    FlightSound sound(FlightSound::Engine::kPiston);
    sound.set({1.0, 0.0, 0.0, 0.0, 1.0});
    play(sound, 10.0);
    const auto samples = play(sound, 2.0);
    // 2,700 turns per minute are 90 beats per second.
    CHECK(strength(samples, 90.0) > 10.0 * strength(samples, 80.0));
    CHECK(strength(samples, 90.0) > 10.0 * strength(samples, 100.0));
}

TEST_CASE("The sound follows the aircraft", "[game][sound]") {
    const auto load = [](const char* id) {
        return aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                     "assets/aircraft" / id / "aircraft.cfg")
            .value();
    };
    simulation::AircraftState state;
    state.fuel_kg = 100.0;
    state.velocity_ecef_m_s = {0.0, 30.0, 40.0};
    state.on_ground = true;
    state.throttle = 0.45;
    auto sound = game::sound_state(load("f16c"), state, 0.8);
    CHECK_THAT(sound.engine, WithinAbs(0.5, 1e-12));
    CHECK(sound.burner == 0.0);
    CHECK_THAT(sound.airspeed_m_s, WithinAbs(50.0, 1e-12));
    CHECK(sound.rolling_m_s == sound.airspeed_m_s);
    CHECK(sound.volume == 0.8);
    state.throttle = 0.95;
    state.on_ground = false;
    sound = game::sound_state(load("f16c"), state, 0.8);
    CHECK(sound.engine == 1.0);
    CHECK_THAT(sound.burner, WithinAbs(0.5, 1e-9));
    CHECK(sound.rolling_m_s == 0.0);
    sound = game::sound_state(load("c172s"), state, 0.8);
    CHECK(sound.engine == 0.95);
    CHECK(sound.burner == 0.0);
    state.fuel_kg = 0.0;
    CHECK(game::sound_state(load("c172s"), state, 0.8).engine == 0.0);
}

TEST_CASE("Controls can change while the sound plays", "[game][sound][threads]") {
    FlightSound sound(FlightSound::Engine::kJet); // For the thread sanitizer.
    std::atomic<bool> stop{false};
    std::thread audio([&] {
        std::array<float, 512> samples{};
        while (!stop) {
            sound.fill(samples);
        }
    });
    for (int i = 0; i < 2000; ++i) {
        sound.set({i % 2 == 0 ? 1.0 : 0.0, 0.0, 100.0, 0.0, 1.0});
    }
    stop = true;
    audio.join();
    SUCCEED("No data race");
}

TEST_CASE("Under the helmet it is quieter, above all at high frequencies", "[game][sound]") {
    const SoundState flight{0.8, 0.0, 200.0, 0.0, 1.0};
    SoundState worn = flight;
    worn.helmet = 1.0;
    FlightSound outside(FlightSound::Engine::kJet);
    FlightSound inside(FlightSound::Engine::kJet);
    outside.set(flight);
    inside.set(worn);
    play(outside, 8.0); // Until the engine has settled: exp(-8 / 0.8) is 5e-5.
    play(inside, 8.0);
    const auto open = play(outside, 1.0);
    const auto muffled = play(inside, 1.0);
    CHECK(loudness(muffled) < 0.3 * loudness(open));
    CHECK(loudness(muffled) > 0.02 * loudness(open)); // The engine can still be heard.
    // The upper tone of the fan, 1,900 + 3,100 * 0.8 Hz: 0.3 times two filters at 450 Hz is 0.003.
    CHECK(strength(muffled, 4380.0) < 0.02 * strength(open, 4380.0));
}

TEST_CASE("The radio opens with a short hiss, also in silence", "[game][sound]") {
    FlightSound sound(FlightSound::Engine::kJet);
    sound.set({0.0, 0.0, 0.0, 0.0, 1.0, 1.0});
    play(sound, 1.0);
    const double before = loudness(play(sound, 0.15));
    sound.open_radio();
    CHECK(loudness(play(sound, 0.15)) > 1.5 * before);
    CHECK(loudness(play(sound, 0.15)) < 1.2 * before);
    // Not with the sound switched off.
    sound.set({0.0, 0.0, 0.0, 0.0, 0.0, 1.0});
    play(sound, 1.0);
    sound.open_radio();
    CHECK(loudness(play(sound, 0.15)) < 1e-4);
}

TEST_CASE("Combat audio cues reach the mixer without overriding mute", "[sound][combat]") {
    for (bool launch : {false, true}) {
        FlightSound base(FlightSound::Engine::kJet), cue(FlightSound::Engine::kJet);
        SoundState state;
        state.volume = 1;
        base.set(state);
        cue.set(state);
        if (launch)
            cue.launched();
        else
            cue.acquired();
        const auto heard = play(cue, 1);
        CHECK(heard != play(base, 1));
        for (float sample : heard)
            REQUIRE(std::abs(sample) <= 1);
        FlightSound silent(FlightSound::Engine::kJet);
        silent.acquired();
        silent.launched();
        CHECK(std::ranges::all_of(play(silent, 1), [](float sample) { return sample == 0; }));
    }
}

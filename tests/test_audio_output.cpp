// SDL's dummy driver plays to nobody, in real time. Needs SDL but no sound card.
#include "engine/platform/audio_output.h"
#include "engine/platform/voice_audio.h"

#include <SDL3/SDL.h>
#include <atomic>
#include <catch_amalgamated.hpp>
#include <chrono>
#include <cstddef>
#include <thread>
#include <vector>

using namespace circuit;

TEST_CASE("The sound device asks for samples until it is closed", "[audio]") {
    REQUIRE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy"));
    std::atomic<std::size_t> played{0};
    {
        auto output = platform::AudioOutput::open(48'000, [&](std::span<float> samples) {
            for (float& sample : samples) {
                sample = 0.0F;
            }
            played += samples.size();
        });
        REQUIRE(output);
        const platform::AudioOutput moved = std::move(output).value();
        const auto give_up = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (played < 4'800 && std::chrono::steady_clock::now() < give_up) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        CHECK(played >= 4'800); // A tenth of a second.
    }
    const std::size_t after_closing = played;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    CHECK(played == after_closing);
    SDL_Quit();
}

TEST_CASE("Without a sound device there is an error to go on with", "[audio]") {
    REQUIRE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "no-such-driver"));
    const auto output = platform::AudioOutput::open(48'000, [](std::span<float>) {});
    REQUIRE_FALSE(output);
    CHECK_THAT(output.error().message, Catch::Matchers::ContainsSubstring("sound"));
    SDL_Quit();
}

TEST_CASE("The microphone records and the loudspeaker plays what it is given", "[audio]") {
    REQUIRE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy"));
    const auto give_up = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    const auto wait = [&](const auto& done) {
        while (!done() && std::chrono::steady_clock::now() < give_up) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return done();
    };
    CHECK_FALSE(platform::Microphone::names().empty());
    {
        auto microphone =
            platform::Microphone::open(8'000, "no such microphone"); // The system's choice then.
        REQUIRE(microphone);
        std::size_t heard = 0;
        CHECK(wait([&] { return (heard += microphone.value().read().size()) >= 800; }));
        auto loudspeaker = platform::Loudspeaker::open(8'000);
        REQUIRE(loudspeaker);
        CHECK(loudspeaker.value().queued() == 0);
        loudspeaker.value().play(std::vector<float>(1'600, 0.5F));
        CHECK(loudspeaker.value().queued() > 0);
        // SDL keeps the last few back until it knows what follows: changing the rate to the device's takes
        // samples on both sides. Its filter reaches six ahead, and the place to fill may be between two.
        CHECK(wait([&] { return loudspeaker.value().queued() <= 7; }));
    }
    SDL_Quit();
    REQUIRE(SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "no-such-driver"));
    CHECK_FALSE(platform::Microphone::open(8'000, ""));
    CHECK_FALSE(platform::Loudspeaker::open(8'000));
    CHECK(platform::Microphone::names().empty());
}

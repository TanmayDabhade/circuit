#include "game/hud.h"
#include "game/radio_panel.h"
#include "game/voice_codec.h"
#include "game/voice_radio.h"

#include <algorithm>
#include <array>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <cstdint>
#include <functional>
#include <numbers>
#include <span>
#include <string>
#include <vector>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using game::kVoiceFrame;
using game::kVoiceRate;

namespace {

std::vector<float> tone(double hz, double seconds, double loud) {
    std::vector<float> samples(static_cast<std::size_t>(seconds * kVoiceRate));
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const double turns = hz * static_cast<double>(i) / kVoiceRate;
        samples[i] = static_cast<float>(loud * std::sin(2.0 * std::numbers::pi * turns));
    }
    return samples;
}

/// How much of a frequency there is, as the height of its wave.
double amount(std::span<const float> samples, double hz) {
    double in = 0.0;
    double across = 0.0;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const double angle = 2.0 * std::numbers::pi * hz * static_cast<double>(i) / kVoiceRate;
        in += samples[i] * std::sin(angle);
        across += samples[i] * std::cos(angle);
    }
    return 2.0 * std::hypot(in, across) / static_cast<double>(samples.size());
}

std::vector<net::Voice> spoken(const std::vector<float>& samples, std::uint16_t burst = 1) {
    game::VoiceSender sender(static_cast<std::uint16_t>(burst - 1));
    auto frames = sender.update(samples, true, net::kSquadChannel);
    for (const net::Voice& each : sender.update({}, false, net::kSquadChannel)) {
        frames.push_back(each);
    }
    return frames;
}

} // namespace

TEST_CASE("Speech is coded as IMA ADPCM", "[radio]") {
    // A wave of 700 Hz at 8,000 samples a second. The bytes and the samples that come back are those of
    // another implementation: lin2adpcm and adpcm2lin of Python's audioop, first sample in the upper half.
    constexpr std::array<std::int16_t, 24> kWave{0,     4180,  7128,  7975,  6472,  3061,  -1251, -5196,
                                                 -7608, -7779, -5657, -1868, 2472,  6083,  7902,  7391,
                                                 4702,  628,   -3632, -6821, -8000, -6821, -3632, 628};
    constexpr std::array<std::uint8_t, 12> kCoded{0x07, 0x77, 0x77, 0xFF, 0xFC, 0x24,
                                                  0x33, 0x28, 0xCC, 0xBB, 0x80, 0x44};
    constexpr std::array<std::int16_t, 24> kBack{0,     11,    41,    104,   240,   533,   -98,   -1455,
                                                 -4365, -8107, -5591, -1474, 2400,  5922,  8209,  7794,
                                                 4392,  275,   -3599, -7121, -7578, -7163, -3761, 356};
    std::array<std::uint8_t, 12> coded{};
    game::AdpcmState state;
    game::adpcm_encode(kWave, coded, state);
    CHECK(coded == kCoded);
    CHECK(state == game::AdpcmState{356, 67});
    std::array<std::int16_t, 24> back{};
    state = {};
    game::adpcm_decode(coded, back, state);
    CHECK(back == kBack);
}

TEST_CASE("The sender speaks while the key is held", "[radio]") {
    game::VoiceSender sender(7);
    CHECK(sender.update(tone(1000.0, 0.1, 0.5), false, 2).empty());
    CHECK_FALSE(sender.talking());
    // 0.1 s are two frames of 40 ms and a half one, which waits.
    auto frames = sender.update(tone(1000.0, 0.1, 0.5), true, 2);
    REQUIRE(frames.size() == 2);
    CHECK(sender.talking());
    CHECK(sender.level() > 0.3F);
    CHECK(frames[0].channel == 2);
    CHECK(frames[1].sequence == 1);
    CHECK_FALSE(frames[1].last);
    // The channel is that of the moment the key went down.
    frames = sender.update({}, false, 3);
    REQUIRE(frames.size() == 1);
    CHECK(frames[0].last);
    CHECK(frames[0].channel == 2);
    CHECK_FALSE(sender.talking());
    const auto burst = frames[0].burst;
    frames = sender.update(tone(1000.0, 0.05, 0.5), true, 3);
    REQUIRE(frames.size() == 1);
    CHECK(frames[0].burst != burst);
    CHECK(frames[0].sequence == 0);
    // A radio that is off sends nothing.
    game::VoiceSender off(1);
    CHECK(off.update(tone(1000.0, 0.1, 0.5), true, net::kRadioOff).empty());
}

TEST_CASE("A voice arrives through the radio, quiet or loud", "[radio]") {
    for (const double loud : {0.06, 0.9}) {
        CAPTURE(loud);
        game::VoiceReceiver receiver;
        for (const net::Voice& each : spoken(tone(1000.0, 0.3, loud))) {
            receiver.add(each);
            CHECK(receiver.speakers().empty()); // Nothing was played yet.
        }
        std::vector<float> sound(static_cast<std::size_t>(0.2 * kVoiceRate));
        receiver.fill(sound);
        CHECK(receiver.speakers() == std::vector<std::uint16_t>{0});
        // tanh(0.6) is 0.54 at most, and 0.51 of that is the fundamental. Two filters at 300 Hz take a little
        // at 1,000 Hz, which the level makes up for.
        CHECK(amount(sound, 1000.0) > 0.4);
        CHECK(amount(sound, 1000.0) < 0.6);
        CHECK(amount(sound, 2100.0) < 0.02);
    }
    // The hum of an engine stays out: 50 Hz is 2.6 octaves below, 12 dB each for two filters of first order.
    const auto both = [] {
        auto samples = tone(1000.0, 0.3, 0.2);
        const auto hum = tone(50.0, 0.3, 0.2);
        std::ranges::transform(samples, hum, samples.begin(), std::plus<>());
        return samples;
    }();
    game::VoiceReceiver receiver;
    for (const net::Voice& each : spoken(both)) {
        receiver.add(each);
    }
    std::vector<float> sound(static_cast<std::size_t>(0.2 * kVoiceRate));
    receiver.fill(sound);
    CHECK(amount(sound, 50.0) < 0.1 * amount(sound, 1000.0));
}

TEST_CASE("The receiver copes with loss, disorder and late friends", "[radio]") {
    const auto frames = spoken(tone(1000.0, 1.0, 0.5));
    REQUIRE(frames.size() == 25);
    game::VoiceReceiver receiver;
    std::vector<float> frame(kVoiceFrame);
    // One alone is not played: the next may be late.
    receiver.add(frames[1]);
    receiver.fill(frame);
    CHECK(std::ranges::all_of(frame, [](float each) { return each == 0.0F; }));
    receiver.add(frames[0]);
    receiver.add(frames[0]);
    receiver.fill(frame);
    CHECK(amount(frame, 1000.0) > 0.3); // 0, in spite of the order.
    receiver.fill(frame);               // 1.
    receiver.add(frames[3]);
    receiver.fill(frame); // 2 is lost and sounds like 1, half as loud.
    CHECK(amount(frame, 1000.0) > 0.15);
    CHECK(amount(frame, 1000.0) < 0.35);
    receiver.add(frames[2]); // Too late.
    receiver.fill(frame);
    CHECK(amount(frame, 1000.0) > 0.4); // 3.
    // Nothing comes: it fades, and then it is silent and not for ever open.
    for (int i = 0; i < 4; ++i) {
        receiver.fill(frame);
    }
    CHECK(amount(frame, 1000.0) < 0.01);
    CHECK(receiver.speakers().empty());
    // After a long wait many come at once. They are not all played, or the voice would stay behind.
    for (std::size_t i = 4; i < frames.size(); ++i) {
        receiver.add(frames[i]);
    }
    int heard = 0;
    for (int i = 0; i < 25; ++i) {
        receiver.fill(frame);
        heard += receiver.speakers().empty() ? 0 : 1;
    }
    CHECK(heard <= 3);
    CHECK(std::ranges::all_of(frame, [](float each) { return each == 0.0F; }));
}

TEST_CASE("Two friends are heard together, and a new burst after the old one", "[radio]") {
    game::VoiceReceiver receiver;
    const auto add = [&](std::uint16_t player, double hz, std::uint16_t burst) {
        for (net::Voice each : spoken(tone(hz, 0.2, 0.5), burst)) {
            each.player = player;
            receiver.add(each);
        }
    };
    add(4, 1000.0, 1);
    add(9, 1700.0, 1);
    std::vector<float> sound(static_cast<std::size_t>(0.12 * kVoiceRate));
    receiver.fill(sound);
    CHECK(receiver.speakers() == std::vector<std::uint16_t>{4, 9});
    CHECK(amount(sound, 1000.0) > 0.25);
    CHECK(amount(sound, 1700.0) > 0.25);
    std::vector<float> rest(static_cast<std::size_t>(0.1 * kVoiceRate));
    receiver.fill(rest);
    CHECK(receiver.speakers().empty());
    add(4, 1000.0, 2);
    receiver.fill(sound);
    CHECK(receiver.speakers() == std::vector<std::uint16_t>{4});
    receiver.clear();
    CHECK(receiver.speakers().empty());
}

TEST_CASE("The radio panel shows the channels and takes clicks", "[radio]") {
    constexpr glm::uvec2 kWindow{1280, 800};
    net::Roster roster;
    const auto add = [&](std::uint16_t id, const char* name, net::Team team, std::uint8_t channel) {
        roster.players.push_back({id, {name, team, "f16c", "BHAL", channel}, 0});
    };
    add(1, "ICE", net::Team::kBlue, 0);
    add(2, "GOOSE", net::Team::kBlue, 0);
    add(3, "BANDIT", net::Team::kRed, 0);
    add(4, "JESTER", net::Team::kRed, 2);
    game::RadioView radio;
    radio.left_top_px = {16.0F, 400.0F};
    const auto texts = [&] {
        std::vector<std::string> result;
        for (const auto& each : game::radio_panel(radio, roster, 1, kWindow).elements) {
            if (each.kind == game::UiPanel::Element::Kind::kText) {
                result.push_back(each.text);
            }
        }
        return result;
    };
    CHECK(texts() == std::vector<std::string>{"RADIO", "C: talk  L: channel", "SQUAD", "ICE", "GOOSE",
                                              "PRIVATE 1", "PRIVATE 2", "JESTER", "PRIVATE 3", "PRIVATE 4",
                                              "OFF"});
    const auto before = game::radio_panel(radio, roster, 1, kWindow);
    radio.speakers = {2};
    CHECK_FALSE(game::radio_panel(radio, roster, 1, kWindow) == before);
    CHECK(texts()[3] == "GOOSE"); // First, in case there is no room for all.

    // Every channel can be clicked, and the title cannot.
    std::vector<int> clicked;
    for (float y = 400.0F; y < 400.0F + static_cast<float>(before.size_px.y); y += 1.0F) {
        const auto channel = game::channel_at(radio, {40.0F, y}, kWindow);
        const int found = channel ? *channel : -1;
        if (clicked.empty() || clicked.back() != found) {
            clicked.push_back(found);
        }
    }
    CHECK(clicked == std::vector<int>{-1, 0, 1, 2, 3, 4, 5, -1});
    CHECK_FALSE(game::channel_at(radio, {10.0F, 500.0F}, kWindow));
    CHECK(game::next_channel(net::kSquadChannel) == 1);
    CHECK(game::next_channel(net::kPrivateChannels) == net::kRadioOff);
    CHECK(game::next_channel(net::kRadioOff) == net::kSquadChannel);
}

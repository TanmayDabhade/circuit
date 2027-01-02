#include "game/voice_codec.h"

#include <algorithm>
#include <array>

namespace circuit::game {
namespace {

constexpr std::array<int, 89> kSteps{
    7,    8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,   28,
    31,   34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,  118,
    130,  143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,  494,
    544,  598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878, 2066,
    2272, 2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845, 8630,
    9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
constexpr std::array<int, 8> kIndexChange{-1, -1, -1, -1, 2, 4, 6, 8};

/// What the code stands for; both sides follow it, so that they agree.
int apply(unsigned code, AdpcmState& state) {
    const int step = kSteps.at(state.step_index);
    int change = step >> 3;
    change += (code & 4U) != 0 ? step : 0;
    change += (code & 2U) != 0 ? step >> 1 : 0;
    change += (code & 1U) != 0 ? step >> 2 : 0;
    const int value = std::clamp(state.predictor + ((code & 8U) != 0 ? -change : change), -32768, 32767);
    state.predictor = static_cast<std::int16_t>(value);
    state.step_index =
        static_cast<std::uint8_t>(std::clamp(state.step_index + kIndexChange.at(code & 7U), 0, 88));
    return value;
}

unsigned code_for(int sample, const AdpcmState& state) {
    int step = kSteps.at(state.step_index);
    int away = sample - state.predictor;
    unsigned code = 0;
    if (away < 0) {
        code = 8;
        away = -away;
    }
    for (const unsigned bit : {4U, 2U, 1U}) {
        if (away >= step) {
            code |= bit;
            away -= step;
        }
        step >>= 1;
    }
    return code;
}

} // namespace

void adpcm_encode(std::span<const std::int16_t> samples, std::span<std::uint8_t> bytes, AdpcmState& state) {
    const auto next = [&](std::int16_t sample) {
        const unsigned code = code_for(sample, state);
        apply(code, state);
        return code;
    };
    for (std::size_t i = 0; i < std::min(bytes.size(), samples.size() / 2); ++i) {
        const unsigned first = next(samples[2 * i]);
        bytes[i] = static_cast<std::uint8_t>(first << 4U | next(samples[2 * i + 1]));
    }
}

void adpcm_decode(std::span<const std::uint8_t> bytes, std::span<std::int16_t> samples, AdpcmState& state) {
    for (std::size_t i = 0; i < std::min(bytes.size(), samples.size() / 2); ++i) {
        samples[2 * i] = static_cast<std::int16_t>(apply(bytes[i] >> 4U, state));
        samples[2 * i + 1] = static_cast<std::int16_t>(apply(bytes[i] & 15U, state));
    }
}

} // namespace circuit::game

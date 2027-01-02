#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace circuit::game {

/// IMA ADPCM, "Recommended Practices for Enhancing Digital Audio Compatibility in Multimedia Systems",
/// revision 3.00, Interactive Multimedia Association 1992: 4 bits for each sample of 16, which stand for its
/// distance from the one before in steps that grow and shrink with the sound.
struct AdpcmState {
    std::int16_t predictor = 0;
    std::uint8_t step_index = 0; ///< 0 to 88.

    bool operator==(const AdpcmState&) const = default;
};

/// Two samples to a byte, the first in the upper half. `samples` is twice as long as `bytes`.
void adpcm_encode(std::span<const std::int16_t> samples, std::span<std::uint8_t> bytes, AdpcmState& state);
void adpcm_decode(std::span<const std::uint8_t> bytes, std::span<std::int16_t> samples, AdpcmState& state);

} // namespace circuit::game

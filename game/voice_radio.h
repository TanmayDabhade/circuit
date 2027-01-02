#pragma once

#include "engine/net/protocol.h"
#include "game/voice_codec.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace circuit::game {

/// Samples a second. A radio between aircraft carries 300 to 3,400 Hz, and that fits.
inline constexpr int kVoiceRate = 8'000;
inline constexpr std::size_t kVoiceFrame = 2 * net::kVoiceBytes;
static_assert(static_cast<double>(kVoiceFrame) == net::kVoiceFrameS * kVoiceRate);

/// From the microphone to datagrams. It takes out what a radio does not carry and brings quiet and loud
/// voices to about the same level. Main thread, no input or output.
class VoiceSender {
public:
    /// `first_burst`: some number, unlike that of a sender before it.
    explicit VoiceSender(std::uint16_t first_burst) : burst_(first_burst) {}

    /// Once per frame: what the microphone heard since the last one, and whether the key is held. The channel
    /// is that of the moment the key went down.
    std::vector<net::Voice> update(std::span<const float> heard, bool key_down, std::uint8_t channel);

    bool talking() const { return talking_; }
    /// How loud it is now, 0 to 1.
    float level() const { return talking_ ? level_ : 0.0F; }

private:
    net::Voice frame(bool last);

    std::uint16_t burst_;
    std::uint16_t sequence_ = 0;
    std::uint8_t channel_ = net::kSquadChannel;
    bool talking_ = false;
    std::vector<std::int16_t> waiting_; ///< Less than a frame between calls.
    AdpcmState codec_;
    std::array<float, 2> low_{}; ///< Of two filters, one after the other.
    float peak_ = 0.0F;
    float level_ = 0.0F;
};

/// From datagrams to sound. Each speaker waits a moment before being heard, so that datagrams that take
/// longer or come in another order do not tear the voice. Main thread, no input or output, no clock: time is
/// the number of samples that were asked for.
class VoiceReceiver {
public:
    void add(const net::Voice& voice);
    /// The next samples of everybody together, with the sounds of a radio. Zeros if nobody speaks.
    void fill(std::span<float> samples);
    /// Whom one hears now.
    std::vector<std::uint16_t> speakers() const;
    /// Forgets everything, as after another channel was chosen.
    void clear();

private:
    struct Speaker {
        std::uint16_t burst = 0;
        std::map<std::uint16_t, net::Voice> frames; ///< Not heard yet.
        std::uint16_t next = 0;
        bool playing = false;
        bool over = false; ///< Nothing more of this burst is played.
        std::array<std::int16_t, kVoiceFrame> sound{};
        std::size_t played = kVoiceFrame;
        int missing = 0; ///< Frames in a row.
        int silent = 0;  ///< Frames without any news.
    };
    /// Makes the next frame ready. Silence if there is none yet.
    void advance(Speaker& speaker);
    float noise();

    std::map<std::uint16_t, Speaker> speakers_;
    std::uint32_t random_ = 0x9E3779B9U;
    float noise_low_ = 0.0F;
    int tail_left_ = 0; ///< Samples of the hiss after somebody has let the key go.
};

} // namespace circuit::game

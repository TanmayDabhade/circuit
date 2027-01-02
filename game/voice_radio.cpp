#include "game/voice_radio.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace circuit::game {
namespace {

constexpr auto kRate = static_cast<float>(kVoiceRate);

// Estimated, all of them, except the band.
constexpr float kLowestHz = 300.0F;
constexpr float kWantedPeak = 0.6F;
constexpr float kMostGain = 12.0F;
constexpr float kPeakLastsS = 0.8F;
constexpr float kHiss = 0.004F;
constexpr float kTail = 0.05F;
constexpr int kTailSamples = kVoiceRate * 9 / 100;

constexpr std::size_t kFramesBefore = 2; ///< They wait before a burst is heard, which is 80 ms.
constexpr std::size_t kMostFrames = 8;   ///< More than that is late for ever, so some are left out.
constexpr int kMostMissing = 3;          ///< So many lost ones are covered up by the one before.
constexpr int kGoneAfter = 50;           ///< Frames without news, two seconds.

} // namespace

std::vector<net::Voice> VoiceSender::update(std::span<const float> heard, bool key_down,
                                            std::uint8_t channel) {
    std::vector<net::Voice> frames;
    if (key_down && !talking_ && channel < net::kRadioOff) {
        talking_ = true;
        channel_ = channel;
        ++burst_;
        sequence_ = 0;
        waiting_.clear();
        codec_ = {};
        low_ = {};
        peak_ = level_ = 0.0F;
    }
    if (!talking_) {
        return frames;
    }
    const float follow = 1.0F - std::exp(-2.0F * std::numbers::pi_v<float> * kLowestHz / kRate);
    const float fade = std::exp(-1.0F / (kPeakLastsS * kRate));
    level_ *= 0.8F;
    for (float sample : heard) {
        sample = std::isfinite(sample) ? std::clamp(sample, -1.0F, 1.0F) : 0.0F;
        for (float& low : low_) {
            low += follow * (sample - low);
            sample -= low;
        }
        peak_ = std::max(std::abs(sample), peak_ * fade);
        const float gain = std::min(kWantedPeak / std::max(peak_, 1e-6F), kMostGain);
        sample = std::clamp(sample * gain, -1.0F, 1.0F);
        level_ = std::max(level_, std::abs(sample));
        waiting_.push_back(static_cast<std::int16_t>(std::lround(sample * 32767.0F)));
    }
    while (waiting_.size() > kVoiceFrame) { // One stays, to be the last if the key goes up.
        frames.push_back(frame(false));
    }
    if (!key_down) {
        waiting_.resize(kVoiceFrame);
        frames.push_back(frame(true));
        talking_ = false;
    }
    return frames;
}

net::Voice VoiceSender::frame(bool last) {
    net::Voice voice{.channel = channel_,
                     .burst = burst_,
                     .sequence = sequence_++,
                     .last = last,
                     .predictor = codec_.predictor,
                     .step_index = codec_.step_index};
    adpcm_encode(std::span(waiting_).first(kVoiceFrame), voice.samples, codec_);
    waiting_.erase(waiting_.begin(), waiting_.begin() + static_cast<std::ptrdiff_t>(kVoiceFrame));
    return voice;
}

void VoiceReceiver::add(const net::Voice& voice) {
    const auto [found, added] = speakers_.try_emplace(voice.player);
    Speaker& speaker = found->second;
    if (added || speaker.burst != voice.burst) {
        speaker = Speaker{};
        speaker.burst = voice.burst;
        speaker.next = voice.sequence; // Who tunes in later hears the rest.
    }
    speaker.silent = 0;
    if (!speaker.playing && !speaker.over) {
        speaker.next = std::min(speaker.next, voice.sequence);
    }
    if (!speaker.over && voice.sequence >= speaker.next) {
        speaker.frames.emplace(voice.sequence, voice);
    }
}

void VoiceReceiver::advance(Speaker& speaker) {
    speaker.played = 0;
    ++speaker.silent;
    if (speaker.over) {
        speaker.sound.fill(0);
        return;
    }
    if (!speaker.playing) {
        if (speaker.frames.size() < kFramesBefore &&
            (speaker.frames.empty() || !speaker.frames.rbegin()->second.last)) {
            speaker.sound.fill(0);
            return;
        }
        speaker.playing = true;
        speaker.next = speaker.frames.begin()->first;
    }
    if (speaker.frames.size() > kMostFrames) {
        while (speaker.frames.size() > kFramesBefore) {
            speaker.frames.erase(speaker.frames.begin());
        }
        speaker.next = speaker.frames.begin()->first;
    }
    if (const auto found = speaker.frames.find(speaker.next); found != speaker.frames.end()) {
        const net::Voice& voice = found->second;
        AdpcmState codec{voice.predictor, voice.step_index};
        adpcm_decode(voice.samples, speaker.sound, codec);
        speaker.missing = 0;
        ++speaker.next;
        if (voice.last) {
            speaker.over = true;
            speaker.playing = false;
            tail_left_ = kTailSamples + static_cast<int>(kVoiceFrame);
        }
        speaker.frames.erase(found);
        return;
    }
    // Lost or late: the last sound again, fainter each time.
    if (++speaker.missing > kMostMissing) {
        speaker.sound.fill(0);
        speaker.playing = !speaker.frames.empty();
        if (speaker.playing) {
            speaker.next = speaker.frames.begin()->first;
        }
        return;
    }
    for (std::int16_t& sample : speaker.sound) {
        sample = static_cast<std::int16_t>(sample / 2);
    }
    if (!speaker.frames.empty()) { // Later ones are there, so this one is not expected any more.
        ++speaker.next;
    }
}

float VoiceReceiver::noise() {
    random_ ^= random_ << 13U; // Marsaglia's xorshift.
    random_ ^= random_ >> 17U;
    random_ ^= random_ << 5U;
    const float white = static_cast<float>(random_) / 2'147'483'648.0F - 1.0F;
    noise_low_ += 0.2F * (white - noise_low_);
    return white - noise_low_;
}

void VoiceReceiver::fill(std::span<float> samples) {
    for (float& out : samples) {
        float sum = 0.0F;
        bool open = false;
        for (auto& [id, speaker] : speakers_) {
            if (speaker.played >= kVoiceFrame) {
                advance(speaker);
            }
            open = open || speaker.playing;
            sum += static_cast<float>(speaker.sound.at(speaker.played++)) / 32768.0F;
        }
        if (tail_left_ > 0) {
            --tail_left_;
            sum += tail_left_ < kTailSamples
                       ? kTail * static_cast<float>(tail_left_) / static_cast<float>(kTailSamples) * noise()
                       : 0.0F;
        }
        if (open) {
            sum += kHiss * noise();
        }
        out = std::tanh(sum);
    }
    std::erase_if(speakers_, [](const auto& each) { return each.second.silent > kGoneAfter; });
}

std::vector<std::uint16_t> VoiceReceiver::speakers() const {
    std::vector<std::uint16_t> result;
    for (const auto& [id, speaker] : speakers_) {
        if (speaker.playing) {
            result.push_back(id);
        }
    }
    return result;
}

void VoiceReceiver::clear() {
    speakers_.clear();
    tail_left_ = 0;
}

} // namespace circuit::game

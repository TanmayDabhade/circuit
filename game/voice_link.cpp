#include "game/voice_link.h"

#include "engine/core/log.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <utility>
#include <vector>

namespace circuit::game {
namespace {

constexpr double kSilentS = 2.0;

/// Another number in every flight, so that nobody takes its first burst for an old one.
std::uint16_t some_number() {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<std::uint16_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

} // namespace

VoiceLink::VoiceLink(std::string microphone)
    : microphone_name_(std::move(microphone)), sender_(some_number()) {}

std::string VoiceLink::update(Multiplayer& multiplayer, bool key_down, double volume, double frame_s) {
    std::string news;
    if (key_down && multiplayer.channel() == net::kRadioOff) {
        key_down = false;
        news = "The radio is off. <L> chooses a channel";
    }
    if (key_down && !microphone_ && !failed_) {
        if (auto opened = platform::Microphone::open(kVoiceRate, microphone_name_)) {
            microphone_.emplace(std::move(opened).value());
        } else {
            failed_ = true;
            core::log_warning("{}", opened.error().message);
        }
    }
    if (key_down && failed_) {
        news = "No microphone. Choose one under Setup";
    }
    const std::vector<float> heard = microphone_ ? microphone_->read() : std::vector<float>();
    multiplayer.talk(sender_.update(heard, key_down && microphone_, multiplayer.channel()));
    // A microphone that may not be used delivers zeros, or nothing.
    const bool sound = std::ranges::any_of(heard, [](float each) { return each != 0.0F; });
    silent_s_ = key_down && !sound ? silent_s_ + frame_s : 0.0;
    if (silent_s_ > kSilentS && news.empty()) {
        news = "The microphone is silent. May Circuit use it? See the system's privacy settings";
    }
    hear(multiplayer, volume, frame_s);
    return news;
}

void VoiceLink::hear(Multiplayer& multiplayer, double volume, double frame_s) {
    if (multiplayer.channel() != channel_) {
        channel_ = multiplayer.channel();
        receiver_.clear();
    }
    const std::vector<net::Voice> voices = multiplayer.take_voices();
    for (const net::Voice& each : voices) {
        receiver_.add(each);
    }
    if (!voices.empty() && !loudspeaker_ && !deaf_) {
        if (auto opened = platform::Loudspeaker::open(kVoiceRate)) {
            loudspeaker_.emplace(std::move(opened).value());
        } else {
            deaf_ = true;
            core::log_warning("The radio cannot be heard. {}", opened.error().message);
        }
    }
    // Enough to last until after the next frame, and no more, for it delays the voice.
    const auto wanted = static_cast<std::size_t>(std::clamp(2.5 * frame_s, 0.06, 0.25) * kVoiceRate);
    const std::size_t queued = loudspeaker_ ? loudspeaker_->queued() : 0;
    if (queued < wanted) {
        // Without a loudspeaker too: the panel shows who speaks.
        std::vector<float> samples(loudspeaker_ ? wanted - queued
                                                : static_cast<std::size_t>(frame_s * kVoiceRate));
        receiver_.fill(samples);
        for (float& sample : samples) {
            sample *= static_cast<float>(volume);
        }
        if (loudspeaker_) {
            loudspeaker_->play(samples);
        }
    }
}

RadioView VoiceLink::view(const Multiplayer& multiplayer, glm::vec2 left_top_px) const {
    return {multiplayer.channel(), sender_.talking(), sender_.level(), receiver_.speakers(), left_top_px};
}

} // namespace circuit::game

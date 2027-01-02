#include "game/callouts.h"
#include "engine/core/file.h"
#include "game/flight_sound.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace circuit::game {
core::Result<void> Callouts::load(const std::filesystem::path& directory) {
    static_assert(FlightSound::kSampleRate == 48000);
    constexpr std::array kNames{"pull_up.pcm", "lock.pcm", "tone.pcm",    "taxi.pcm",  "hold.pcm",
                                "takeoff.pcm", "land.pcm", "traffic.pcm", "stand.pcm", "drop.pcm"};
    static_assert(kNames.size() == kNone);
    for (std::size_t i = 0; i < kNames.size(); ++i) {
        const auto path = directory / kNames[i];
        const auto data = core::read_file(path);
        if (!data)
            return data.error();
        const auto& bytes = data.value();
        if (bytes.empty() || bytes.size() % 2 != 0 || bytes.size() > 320000)
            return core::Error{"Invalid speech clip " + core::to_utf8(path)};
        auto& clip = clips_[i];
        clip.clear();
        clip.reserve(bytes.size() / 2 * 3);
        float previous = 0;
        for (std::size_t j = 0; j < bytes.size(); j += 2) {
            const int raw = bytes[j] + 256 * bytes[j + 1];
            const float value = static_cast<float>(raw >= 32768 ? raw - 65536 : raw) / 32768.F;
            for (int n = 1; n <= 3; ++n)
                clip.push_back(previous + (value - previous) * static_cast<float>(n) / 3.F);
            previous = value;
        }
    }
    return {};
}

void Callouts::tower(Clearance clearance) {
    constexpr std::array kReplies{kTaxi, kHold, kTakeoff, kLand, kTraffic, kStand};
    radio_.store(kReplies.at(static_cast<std::size_t>(clearance)));
}

void Callouts::update(double volume, bool tone, bool tracked, bool pull_up) {
    volume_.store(std::isfinite(volume) ? static_cast<float>(std::clamp(volume, 0., 1.)) : 0.F);
    tone_.store(tone);
    tracked_.store(tracked);
    pull_up_.store(pull_up);
}

void Callouts::mix(std::span<float> samples) noexcept {
    // Discard a release under mute or a higher-priority warning instead of announcing it late.
    const bool drop = dropped_.exchange(false);
    const float volume = volume_.load();
    const bool tone = tone_.load(), tracked = tracked_.load(), danger = pull_up_.load();
    if (volume == 0.F) {
        playing_ = kNone;
        radio_.exchange(kNone);
        had_tone_ = was_tracked_ = false;
        pulse_ = 0;
        return;
    }
    const auto start = [this](Voice voice) {
        playing_ = voice;
        cursor_ = 0;
    };
    if (danger) {
        if (playing_ != kPullUp)
            start(kPullUp);
    } else {
        if (playing_ == kPullUp || (playing_ == kLock && !tracked))
            start(kNone);
        if (tracked && !was_tracked_)
            start(kLock);
        else if (playing_ != kLock) {
            if (const auto reply = radio_.exchange(kNone); reply != kNone)
                start(reply);
            else if (drop && (playing_ == kNone || playing_ == kTone))
                start(kDrop);
            else if (tone && !had_tone_ && playing_ == kNone)
                start(kTone);
        }
    }
    if (tracked != was_tracked_ || tone != had_tone_)
        pulse_ = 0;
    was_tracked_ = tracked;
    had_tone_ = tone;
    for (float& sample : samples) {
        float cue = 0;
        // A steady high tone for our track, two short lower pulses for a threat.
        if (!danger && (tracked || tone)) {
            const int part = pulse_ % 12000;
            if (!tracked || (pulse_ < 24000 && part < 4800)) {
                const float hz = tracked ? 600.F : 960.F;
                cue = (tracked ? .12F : .05F) *
                      std::sin(2.F * std::numbers::pi_v<float> * hz * static_cast<float>(pulse_) / 48000.F);
            }
            pulse_ = (pulse_ + 1) % 48000;
        }
        if (playing_ != kNone) {
            const auto& clip = clips_[playing_];
            if (cursor_ < clip.size()) {
                sample *= .48F;
                cue += .8F * clip[cursor_++];
            }
            if (cursor_ >= clip.size())
                playing_ = kNone;
        }
        sample = std::clamp(sample + volume * cue, -1.F, 1.F);
    }
}
} // namespace circuit::game

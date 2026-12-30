#pragma once

#include "engine/core/result.h"

#include <functional>
#include <memory>
#include <span>

namespace circuit::platform {

/// Fills one channel of samples, within -1 to 1. Runs on the audio thread: it must not allocate, lock, wait
/// or throw, and what it uses must outlive the AudioOutput (docs/decisions/0008-sound.md).
using AudioSource = std::function<void(std::span<float>)>;

/// The computer's present loudspeaker or headphones. Needs a VideoSession.
class AudioOutput {
public:
    /// Starts playing. Fails if there is no device; the caller then goes on in silence.
    static core::Result<AudioOutput> open(int sample_rate_hz, AudioSource source);

    AudioOutput(AudioOutput&&) noexcept;
    AudioOutput& operator=(AudioOutput&&) noexcept;
    AudioOutput(const AudioOutput&) = delete;
    AudioOutput& operator=(const AudioOutput&) = delete;
    ~AudioOutput(); ///< Afterwards the source is not called any more.

private:
    struct Device;
    explicit AudioOutput(std::unique_ptr<Device> device);

    std::unique_ptr<Device> device_; ///< Its address is known to the audio thread, so it stays in place.
};

} // namespace circuit::platform

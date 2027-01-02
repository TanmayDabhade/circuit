#pragma once

#include "engine/core/result.h"

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/// One channel of samples within -1 to 1, for the radio. SDL's own threads move them between its queues and
/// the devices, so everything here belongs to the main thread (docs/decisions/0012-voice-radio.md). Both need
/// a VideoSession.
namespace circuit::platform {

/// It records from open() until it is destroyed. macOS asks the player once whether it may.
class Microphone {
public:
    /// What can be chosen, as the system names it. Opens nothing.
    static std::vector<std::string> names();
    /// The one of this name, or the system's present choice if it is empty or not there.
    static core::Result<Microphone> open(int sample_rate_hz, std::string_view name);

    Microphone(Microphone&&) noexcept;
    Microphone& operator=(Microphone&&) noexcept;
    ~Microphone();

    /// What was recorded since the last call.
    std::vector<float> read();

private:
    struct Device;
    explicit Microphone(std::unique_ptr<Device> device);
    std::unique_ptr<Device> device_;
};

/// Plays what it is given, beside AudioOutput.
class Loudspeaker {
public:
    static core::Result<Loudspeaker> open(int sample_rate_hz);

    Loudspeaker(Loudspeaker&&) noexcept;
    Loudspeaker& operator=(Loudspeaker&&) noexcept;
    ~Loudspeaker();

    /// Samples that wait to be played.
    std::size_t queued() const;
    void play(std::span<const float> samples);

private:
    struct Device;
    explicit Loudspeaker(std::unique_ptr<Device> device);
    std::unique_ptr<Device> device_;
};

} // namespace circuit::platform

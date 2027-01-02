#include "engine/platform/voice_audio.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <format>
#include <utility>

namespace circuit::platform {
namespace {

/// SDL's sound system, which counts its users.
class SoundSystem {
public:
    SoundSystem() : started_(SDL_InitSubSystem(SDL_INIT_AUDIO)) {}
    SoundSystem(const SoundSystem&) = delete;
    SoundSystem& operator=(const SoundSystem&) = delete;
    ~SoundSystem() {
        if (started_) {
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
        }
    }
    bool started() const { return started_; }

private:
    bool started_;
};

/// A device and its queue.
class Stream {
public:
    Stream() = default;
    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;
    ~Stream() { SDL_DestroyAudioStream(stream_); } // Ignores null.

    bool open(SDL_AudioDeviceID device, int sample_rate_hz) {
        const SDL_AudioSpec format{SDL_AUDIO_F32, 1, sample_rate_hz};
        if (!system_.started()) {
            return false;
        }
        stream_ = SDL_OpenAudioDeviceStream(device, &format, nullptr, nullptr);
        return stream_ != nullptr && SDL_ResumeAudioStreamDevice(stream_);
    }
    SDL_AudioStream* get() const { return stream_; }

private:
    SoundSystem system_; ///< Ends after the stream.
    SDL_AudioStream* stream_ = nullptr;
};

struct Recorder {
    SDL_AudioDeviceID id = 0;
    std::string name;
};

/// Needs the sound system.
std::vector<Recorder> recorders() {
    std::vector<Recorder> found;
    int count = 0;
    SDL_AudioDeviceID* const ids = SDL_GetAudioRecordingDevices(&count);
    for (int i = 0; ids != nullptr && i < count; ++i) {
        if (const char* const name = SDL_GetAudioDeviceName(ids[i])) {
            found.push_back({ids[i], name});
        }
    }
    SDL_free(ids);
    return found;
}

} // namespace

struct Microphone::Device {
    Stream stream;
};
struct Loudspeaker::Device {
    Stream stream;
};

std::vector<std::string> Microphone::names() {
    const SoundSystem system;
    std::vector<std::string> names;
    if (system.started()) {
        for (Recorder& each : recorders()) {
            names.push_back(std::move(each.name));
        }
    }
    return names;
}

core::Result<Microphone> Microphone::open(int sample_rate_hz, std::string_view name) {
    const SoundSystem system; // Or there would be nothing to choose from.
    SDL_AudioDeviceID id = SDL_AUDIO_DEVICE_DEFAULT_RECORDING;
    if (system.started() && !name.empty()) {
        const auto all = recorders();
        const auto chosen = std::ranges::find(all, name, &Recorder::name);
        if (chosen != all.end()) {
            id = chosen->id;
        }
    }
    auto device = std::make_unique<Device>();
    if (!device->stream.open(id, sample_rate_hz)) {
        return core::Error{std::format("Could not open a microphone: {}", SDL_GetError())};
    }
    return Microphone(std::move(device));
}

std::vector<float> Microphone::read() {
    SDL_AudioStream* const stream = device_->stream.get();
    const int bytes = SDL_GetAudioStreamAvailable(stream);
    std::vector<float> samples(static_cast<std::size_t>(std::max(bytes, 0)) / sizeof(float));
    const int got = samples.empty()
                        ? 0
                        : SDL_GetAudioStreamData(stream, samples.data(),
                                                 static_cast<int>(samples.size() * sizeof(float)));
    samples.resize(static_cast<std::size_t>(std::max(got, 0)) / sizeof(float));
    return samples;
}

core::Result<Loudspeaker> Loudspeaker::open(int sample_rate_hz) {
    auto device = std::make_unique<Device>();
    if (!device->stream.open(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, sample_rate_hz)) {
        return core::Error{std::format("Could not open a sound device: {}", SDL_GetError())};
    }
    return Loudspeaker(std::move(device));
}

std::size_t Loudspeaker::queued() const {
    return static_cast<std::size_t>(std::max(SDL_GetAudioStreamQueued(device_->stream.get()), 0)) /
           sizeof(float);
}

void Loudspeaker::play(std::span<const float> samples) {
    SDL_PutAudioStreamData(device_->stream.get(), samples.data(),
                           static_cast<int>(samples.size() * sizeof(float)));
}

Microphone::Microphone(std::unique_ptr<Device> device) : device_(std::move(device)) {}
Microphone::Microphone(Microphone&&) noexcept = default;
Microphone& Microphone::operator=(Microphone&&) noexcept = default;
Microphone::~Microphone() = default;

Loudspeaker::Loudspeaker(std::unique_ptr<Device> device) : device_(std::move(device)) {}
Loudspeaker::Loudspeaker(Loudspeaker&&) noexcept = default;
Loudspeaker& Loudspeaker::operator=(Loudspeaker&&) noexcept = default;
Loudspeaker::~Loudspeaker() = default;

} // namespace circuit::platform

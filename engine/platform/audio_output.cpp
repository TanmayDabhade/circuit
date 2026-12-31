#include "engine/platform/audio_output.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <utility>

namespace circuit::platform {

struct AudioOutput::Device {
    explicit Device(AudioSource samples) : source(std::move(samples)) {}
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    ~Device() {
        SDL_DestroyAudioStream(stream); // Waits for a running callback. Ignores null.
        if (subsystem) {
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
        }
    }

    static void SDLCALL more(void* self, SDL_AudioStream* stream, int needed_bytes, int /*total_bytes*/) {
        auto& device = *static_cast<Device*>(self);
        int left = needed_bytes / static_cast<int>(sizeof(float));
        while (left > 0) {
            const int count = std::min(left, static_cast<int>(device.buffer.size()));
            const std::span part(device.buffer.data(), static_cast<std::size_t>(count));
            device.source(part);
            SDL_PutAudioStreamData(stream, part.data(), count * static_cast<int>(sizeof(float)));
            left -= count;
        }
    }

    AudioSource source;
    std::array<float, 512> buffer{};
    SDL_AudioStream* stream = nullptr;
    bool subsystem = false;
};

core::Result<AudioOutput> AudioOutput::open(int sample_rate_hz, AudioSource source) {
    auto device = std::make_unique<Device>(std::move(source));
    device->subsystem = SDL_InitSubSystem(SDL_INIT_AUDIO);
    if (!device->subsystem) {
        return core::Error{std::format("Could not start the sound system: {}", SDL_GetError())};
    }
    const SDL_AudioSpec format{SDL_AUDIO_F32, 1, sample_rate_hz};
    device->stream =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, &Device::more, device.get());
    if (device->stream == nullptr || !SDL_ResumeAudioStreamDevice(device->stream)) {
        return core::Error{std::format("Could not open a sound device: {}", SDL_GetError())};
    }
    return AudioOutput(std::move(device));
}

AudioOutput::AudioOutput(std::unique_ptr<Device> device) : device_(std::move(device)) {}
AudioOutput::AudioOutput(AudioOutput&&) noexcept = default;
AudioOutput& AudioOutput::operator=(AudioOutput&&) noexcept = default;
AudioOutput::~AudioOutput() = default;

} // namespace circuit::platform

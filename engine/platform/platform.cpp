#include "engine/platform/platform.h"

#include "engine/core/file.h"
#include "engine/core/log.h"

#include <SDL3/SDL.h>
#include <cstdint>
#include <format>
#include <memory>

namespace circuit::platform {

core::Result<VideoSession> VideoSession::start() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return core::Error{std::format("Could not start the video system: {}", SDL_GetError())};
    }
    // The keyboard is enough to fly, so this is not a reason to stop.
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        core::log_warning("Gamepads and joysticks are not available: {}", SDL_GetError());
    }
    return VideoSession();
}

VideoSession::~VideoSession() {
    if (active_) {
        SDL_Quit();
    }
}

std::chrono::nanoseconds input_time() {
    return std::chrono::nanoseconds(SDL_GetTicksNS());
}

core::Result<std::filesystem::path> resource_directory() {
    const char* base = SDL_GetBasePath(); // Owned by SDL.
    if (base == nullptr) {
        return core::Error{std::format("Could not find the application folder: {}", SDL_GetError())};
    }
    return core::path_from_utf8(base);
}

core::Result<std::filesystem::path> user_directory() {
    // Not "Circuit": the earlier Rust game of that name keeps its saves there.
    const std::unique_ptr<char, decltype(&SDL_free)> folder(SDL_GetPrefPath(nullptr, "Circuit Simulator"),
                                                            &SDL_free);
    if (!folder) {
        return core::Error{std::format("Could not create the settings folder: {}", SDL_GetError())};
    }
    return core::path_from_utf8(folder.get());
}

void show_error_dialog(const std::string& message) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Circuit", message.c_str(), nullptr);
}

core::Result<void> save_png(const core::Image& image, const std::filesystem::path& path) {
    const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_CreateSurfaceFrom(static_cast<int>(image.width), static_cast<int>(image.height),
                              SDL_PIXELFORMAT_RGBA32,
                              const_cast<std::uint8_t*>(image.rgba.data()), // SDL only reads it here.
                              static_cast<int>(image.width) * 4),
        &SDL_DestroySurface);
    if (!surface || !SDL_SavePNG(surface.get(), core::to_utf8(path).c_str())) {
        return core::Error{std::format("Could not write {}: {}", core::to_utf8(path), SDL_GetError())};
    }
    return {};
}

} // namespace circuit::platform

#pragma once

#include "engine/core/image.h"
#include "engine/core/result.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <utility>

namespace circuit::platform {

/// Keeps the operating system's video and event services running. Create one, on the main thread, before any
/// Window, and destroy it last.
class VideoSession {
public:
    static core::Result<VideoSession> start();

    VideoSession(VideoSession&& other) noexcept : active_(std::exchange(other.active_, false)) {}
    VideoSession& operator=(VideoSession&&) = delete;
    VideoSession(const VideoSession&) = delete;
    VideoSession& operator=(const VideoSession&) = delete;
    ~VideoSession();

private:
    VideoSession() = default;
    bool active_ = true;
};

/// Now, on the clock that stamps key changes. It never runs backwards.
std::chrono::nanoseconds input_time();

/// Where the application's read-only files are: Contents/Resources in a macOS bundle, otherwise the folder of
/// the executable. Never the working directory.
core::Result<std::filesystem::path> resource_directory();

/// The per-user writable folder for settings, logs and screenshots. Created if missing.
core::Result<std::filesystem::path> user_directory();

/// Shows a blocking error dialog, for failures that happen before there is a window to draw in.
void show_error_dialog(const std::string& message);

core::Result<void> save_png(const core::Image& image, const std::filesystem::path& path);

} // namespace circuit::platform

#pragma once

#include "engine/core/result.h"
#include "engine/rendering/graphics_quality.h"

#include <filesystem>
#include <glm/vec2.hpp>

namespace circuit::game {

/// The player's preferences, kept in the platform's per-user folder.
struct Settings {
    glm::uvec2 window_size{1280, 800};
    bool fullscreen = false;
    rendering::GraphicsQuality quality = rendering::GraphicsQuality::kBalanced;
    double volume = 0.7; ///< 0 is silent, 1 full.
};

/// Reads `path`, writing a commented file with the defaults if there is none. A damaged file is an error and
/// is left alone, so the caller can tell the player and continue with defaults.
core::Result<Settings> load_settings(const std::filesystem::path& path);

} // namespace circuit::game

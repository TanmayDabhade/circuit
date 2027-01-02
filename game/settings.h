#pragma once

#include "engine/core/result.h"
#include "engine/rendering/graphics_quality.h"
#include "game/cloud_cover.h"
#include "game/weather.h"

#include <filesystem>
#include <glm/vec2.hpp>
#include <string>

namespace circuit::game {

/// The player's preferences, kept in the platform's per-user folder.
struct Settings {
    glm::uvec2 window_size{1280, 800};
    bool fullscreen = false;
    rendering::GraphicsQuality quality = rendering::GraphicsQuality::kBalanced;
    double volume = 0.7;       ///< 0 is silent, 1 full.
    bool tinted_visor = false; ///< Otherwise it is clear.
    CloudCover clouds = CloudCover::kScattered;
    WindStrength wind = WindStrength::kLight;
    /// How much farther the pilot's head turns than the player's, by the sensors in the headphones; 0 is off.
    double head_tracking_gain = 0.0;
    std::string microphone; ///< As the system names it. Empty for the system's choice.

    bool operator==(const Settings&) const = default;
};

/// Reads `path`, writing a commented file with the defaults if there is none. A damaged file is an error and
/// is left alone, so the caller can tell the player and continue with defaults.
core::Result<Settings> load_settings(const std::filesystem::path& path);

/// Replaces the file in one step, so that a crash or a full disk leaves the old one or the new one, whole.
core::Result<void> save_settings(const Settings& settings, const std::filesystem::path& path);

} // namespace circuit::game

#include "game/settings.h"

#include "engine/core/file.h"
#include "engine/core/key_value_file.h"
#include "engine/core/log.h"
#include "game/command_line.h"

#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

namespace circuit::game {
namespace {

std::string file_text(const Settings& settings) {
    const std::string_view quality = settings.quality == rendering::GraphicsQuality::kLow    ? "low"
                                     : settings.quality == rendering::GraphicsQuality::kHigh ? "high"
                                                                                             : "balanced";
    return std::format(R"(# Circuit settings. Delete this file to return to the defaults.
window.width = {}
window.height = {}
window.fullscreen = {}
# low, balanced or high
graphics.quality = {}
# 0 is silent, 1 is loudest
sound.volume = {}
)",
                       settings.window_size.x, settings.window_size.y, settings.fullscreen, quality,
                       settings.volume);
}

} // namespace

core::Result<Settings> load_settings(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        if (const auto saved = save_settings(Settings{}, path); !saved) {
            core::log_warning("{}", saved.error().message); // The defaults work without a file.
        }
        return Settings{};
    }
    const auto file = core::KeyValueFile::load(path);
    if (!file) {
        return file.error();
    }
    const auto width = file.value().number("window.width");
    const auto height = file.value().number("window.height");
    const auto fullscreen = file.value().boolean("window.fullscreen");
    const auto quality_name = file.value().text("graphics.quality");
    if (!width) {
        return width.error();
    }
    if (!height) {
        return height.error();
    }
    if (!fullscreen) {
        return fullscreen.error();
    }
    if (!quality_name) {
        return quality_name.error();
    }
    const auto quality = quality_from_name(quality_name.value());
    if (!quality) {
        return core::Error{
            std::format("{}: graphics.quality must be low, balanced or high", core::to_utf8(path))};
    }
    const auto usable = [](double points) { return points >= 320.0 && points <= 16384.0; };
    if (!usable(width.value()) || !usable(height.value())) {
        return core::Error{std::format("{}: the window size must be 320 to 16384", core::to_utf8(path))};
    }
    Settings settings;
    settings.window_size = glm::uvec2(width.value(), height.value());
    settings.fullscreen = fullscreen.value();
    settings.quality = *quality;
    if (file.value().contains("sound.volume")) { // Files from before there was sound do not have it.
        const auto volume = file.value().number("sound.volume");
        if (!volume) {
            return volume.error();
        }
        if (!(volume.value() >= 0.0 && volume.value() <= 1.0)) {
            return core::Error{std::format("{}: sound.volume must be 0 to 1", core::to_utf8(path))};
        }
        settings.volume = volume.value();
    }
    return settings;
}

core::Result<void> save_settings(const Settings& settings, const std::filesystem::path& path) {
    std::filesystem::path unfinished = path;
    unfinished += ".new";
    const auto failed = [&](const std::string& reason) {
        std::error_code ignored;
        std::filesystem::remove(unfinished, ignored);
        return core::Error{std::format("Could not save {}: {}", core::to_utf8(path), reason)};
    };
    std::ofstream file(unfinished, std::ios::trunc);
    file << file_text(settings);
    file.close();
    if (file.fail()) {
        return failed("writing failed");
    }
    std::error_code error;
    std::filesystem::rename(unfinished, path, error); // Replaces what is there, on Windows too.
    if (error) {
        return failed(error.message());
    }
    return {};
}

} // namespace circuit::game

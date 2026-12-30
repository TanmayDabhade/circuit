#include "game/settings.h"

#include "engine/core/file.h"
#include "engine/core/key_value_file.h"
#include "game/command_line.h"

#include <format>
#include <fstream>
#include <string_view>

namespace circuit::game {
namespace {

constexpr std::string_view kDefaultFile = R"(# Circuit settings. Delete this file to return to the defaults.
window.width = 1280
window.height = 800
window.fullscreen = false
# low, balanced or high
graphics.quality = balanced
# 0 is silent, 1 is loudest
sound.volume = 0.7
)";

} // namespace

core::Result<Settings> load_settings(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        std::ofstream(path) << kDefaultFile;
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

} // namespace circuit::game

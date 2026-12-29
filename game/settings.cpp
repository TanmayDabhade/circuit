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
    return settings;
}

} // namespace circuit::game

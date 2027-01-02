#include "game/settings.h"

#include "engine/core/file.h"
#include "engine/core/key_value_file.h"
#include "engine/core/log.h"
#include "game/command_line.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <string>
#include <string_view>

namespace circuit::game {
namespace {

constexpr std::string_view kSystemsChoice = "default";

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
# The visor on the helmet, which V moves: true is grey, false clear
visor.tinted = {}
# The sky of the next flight: clear, few, scattered, broken or overcast, or rain
sky.clouds = {}
# Its wind: calm, light, moderate or strong
sky.wind = {}
# The pilot's head follows the headphones: 0 is off, 1 to 4 how much farther it turns
head.tracking_gain = {}
# The microphone for the radio with others; "default" is the one that the system uses
radio.microphone = {}
)",
                       settings.window_size.x, settings.window_size.y, settings.fullscreen, quality,
                       settings.volume, settings.tinted_visor, name_of(settings.clouds),
                       name_of(settings.wind), settings.head_tracking_gain,
                       settings.microphone.empty() ? kSystemsChoice : settings.microphone);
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
    if (file.value().contains("visor.tinted")) {
        const auto tinted = file.value().boolean("visor.tinted");
        if (!tinted) {
            return tinted.error();
        }
        settings.tinted_visor = tinted.value();
    }
    if (file.value().contains("sky.clouds")) {
        const auto name = file.value().text("sky.clouds");
        if (!name) {
            return name.error();
        }
        const auto found = std::ranges::find(kCloudCoverNames, name.value());
        if (found == kCloudCoverNames.end()) {
            return core::Error{
                std::format("{}: sky.clouds must be clear, few, scattered, broken, overcast or rain",
                            core::to_utf8(path))};
        }
        settings.clouds = static_cast<CloudCover>(std::distance(kCloudCoverNames.begin(), found));
    }
    if (file.value().contains("sky.wind")) {
        const auto name = file.value().text("sky.wind");
        if (!name) {
            return name.error();
        }
        const auto found = std::ranges::find(kWindNames, name.value());
        if (found == kWindNames.end()) {
            return core::Error{
                std::format("{}: sky.wind must be calm, light, moderate or strong", core::to_utf8(path))};
        }
        settings.wind = static_cast<WindStrength>(std::distance(kWindNames.begin(), found));
    }
    if (file.value().contains("head.tracking_gain")) { // Newer than the first files too.
        const auto gain = file.value().number("head.tracking_gain");
        if (!gain) {
            return gain.error();
        }
        if (!(gain.value() >= 0.0 && gain.value() <= 4.0)) {
            return core::Error{std::format("{}: head.tracking_gain must be 0 to 4", core::to_utf8(path))};
        }
        settings.head_tracking_gain = gain.value();
    }
    if (file.value().contains("radio.microphone")) {
        const auto name = file.value().text("radio.microphone");
        if (!name) {
            return name.error();
        }
        settings.microphone = name.value() == kSystemsChoice ? std::string() : name.value();
    }
    return settings;
}

core::Result<void> save_settings(const Settings& settings, const std::filesystem::path& path) {
    return core::replace_file(path, file_text(settings));
}

} // namespace circuit::game

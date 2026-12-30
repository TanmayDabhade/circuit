#pragma once

#include "engine/core/image.h"
#include "engine/input/input_state.h"
#include "game/flight_start.h"
#include "game/local_time.h"
#include "game/settings.h"

#include <chrono>
#include <glm/vec2.hpp>
#include <optional>
#include <string>
#include <vector>

namespace circuit::game {

/// The menu before and during a flight, without a window: it takes input, holds the choices and draws itself.
/// Every line can be used by keyboard and by mouse.
class Menu {
public:
    /// What the application has to do.
    enum class Action {
        kNewFlight, ///< Begin at start() and local_time().
        kResume,
        kFullscreen, ///< settings().fullscreen changed; so for the volume.
        kVolume,
        kQuit,
    };

    Menu(const Settings& settings, StartPlace start, std::chrono::minutes local_time);

    /// `in_flight`: there is a flight to go back to. `may_restart`: there can be another one.
    void open(bool in_flight, bool may_restart);
    void close() { open_ = false; }
    bool is_open() const { return open_; }
    /// Someone switched it without the menu.
    void set_fullscreen(bool fullscreen);

    std::optional<Action> update(const input::InputState& input, glm::uvec2 window_px);

    StartPlace start() const { return start_; }
    std::chrono::minutes local_time() const { return local_time_; }
    const Settings& settings() const { return settings_; }

    /// Whether image() would differ from the last time it was asked for.
    bool changed() const { return changed_; }
    core::Image image(glm::uvec2 window_px);
    /// Where the image belongs: in the middle of the window.
    glm::ivec2 left_top_px(glm::uvec2 window_px) const;

private:
    enum class Page { kMain, kKeys };
    enum class Item {
        kResume,
        kFly,
        kStart,
        kTime,
        kVolume,
        kQuality,
        kFullscreen,
        kKeys,
        kQuit,
        kBack,
    };

    std::vector<Item> items() const;
    std::string label(Item item) const;
    /// Empty for lines without a choice.
    std::string value(Item item) const;
    glm::uvec2 size_px(glm::uvec2 window_px) const;
    /// The index of the line under a point of the window.
    std::optional<std::size_t> line_at(glm::vec2 window_position_px, glm::uvec2 window_px) const;
    std::optional<Action> activate(Item item);
    std::optional<Action> change(Item item, int direction);

    Settings settings_;
    StartPlace start_;
    std::chrono::minutes local_time_;
    bool open_ = false;
    bool in_flight_ = false;
    bool may_restart_ = true;
    Page page_ = Page::kMain;
    std::size_t selected_ = 0;
    glm::vec2 pointer_px_{-1.0F};
    bool changed_ = true;
};

} // namespace circuit::game

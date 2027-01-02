#pragma once

#include "engine/core/image.h"
#include "engine/input/input_state.h"
#include "game/controls_page.h"
#include "game/settings.h"

#include <cstddef>
#include <glm/vec2.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::game {

/// The page while a flight loads, and the menu during a flight, without a window: it takes
/// input, holds the choices and draws itself. Every line can be used by keyboard and by mouse.
class Menu {
public:
    /// What the application has to do.
    enum class Action {
        kResume,
        kRestart,
        kLeaveFlight, ///< Back to the launch screen.
        kFullscreen,  ///< settings().fullscreen changed; so for the volume.
        kVolume,
        kQuit,
    };

    explicit Menu(const Settings& settings) : settings_(settings) {}

    /// Nothing can be chosen while a flight loads. The last line is what is loaded at the moment.
    void open_loading(std::string_view title, std::vector<std::string> lines);
    /// `may_restart`: the flight is not being recorded or replayed, so it can end before the program does.
    void open_pause(bool may_restart);
    void close() { open_ = false; }
    bool is_open() const { return open_; }
    /// Whether it takes the next key or button, whatever that does elsewhere.
    bool listening() const { return page_ == Page::kKeys && controls_.listening(); }
    /// Someone switched it without the menu.
    void set_fullscreen(bool fullscreen);

    std::optional<Action> update(const input::InputState& input, glm::uvec2 window_px);

    const Settings& settings() const { return settings_; }
    /// The launch screen changes them too.
    void set_settings(const Settings& settings) { settings_ = settings; }

    /// Whether image() would differ from the last time it was asked for.
    bool changed() const { return changed_; }
    core::Image image(glm::uvec2 window_px);
    /// Where the image belongs: in the middle of the window.
    glm::ivec2 left_top_px(glm::uvec2 window_px) const;

private:
    enum class Page { kLoading, kPause, kKeys };
    enum class Item {
        kVolume,
        kFullscreen,
        kResume,
        kRestart,
        kLeaveFlight,
        kKeys,
        kQuit,
        kBack,
    };
    /// Lengths in heights of a capital, from the top of the picture.
    struct Line {
        Item item = Item::kBack;
        float top = 0.0F;
        float height = 0.0F;
    };
    struct Layout {
        std::vector<Line> lines;
        float height = 0.0F; ///< Of the whole picture.
    };

    void open(Page page);
    void show(Page page, std::size_t selected);
    Layout layout() const;
    std::string title() const;
    std::string label(const Line& line) const;
    /// Empty for lines without a choice.
    std::string value(const Line& line) const;
    glm::uvec2 size_px(glm::uvec2 window_px, const Layout& layout) const;
    /// The index of the line under a point of the window.
    std::optional<std::size_t> line_at(glm::vec2 window_position_px, glm::uvec2 window_px,
                                       const Layout& layout) const;
    std::optional<Action> activate(const Line& line);
    std::optional<Action> change(Item item, int direction);
    std::optional<Action> go_back();

    glm::uvec2 controls_size_px(glm::uvec2 window_px) const;
    UiPanel controls_panel(glm::uvec2 window_px);

    Settings settings_;
    ControlsPage controls_{true};
    UiPanel controls_shown_;
    bool open_ = false;
    bool may_restart_ = true;
    Page page_ = Page::kPause;
    Page main_page_ = Page::kPause; ///< Where the keys lead back to.
    std::string loading_title_;
    std::vector<std::string> loading_lines_;
    std::size_t selected_ = 0;
    glm::vec2 pointer_px_{-1.0F};
    bool changed_ = true;
};

} // namespace circuit::game

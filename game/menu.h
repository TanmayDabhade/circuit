#pragma once

#include "engine/core/image.h"
#include "engine/input/input_state.h"
#include "game/flight_plan.h"
#include "game/settings.h"

#include <cstddef>
#include <glm/vec2.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::game {

/// The launch screen, the page while a flight loads, and the menu during a flight, without a window: it takes
/// input, holds the choices and draws itself. Every line can be used by keyboard and by mouse.
class Menu {
public:
    /// What the application has to do.
    enum class Action {
        kFly, ///< Load the flight of plan().
        kResume,
        kRestart,
        kLeaveFlight, ///< Back to the launch screen.
        kFullscreen,  ///< settings().fullscreen changed; so for the volume.
        kVolume,
        kQuit,
    };

    /// `airports` and `aircraft` are what there is to choose from, and `plan` the first choice, one of them.
    Menu(const Settings& settings, FlightPlan plan, std::vector<world::Airfield> airports,
         std::vector<AircraftChoice> aircraft);

    void open_launch_screen();
    /// Nothing can be chosen while a flight loads. `what` is loaded at the moment.
    void open_loading(std::string_view what);
    /// `may_restart`: the flight is not being recorded or replayed, so it can end before the program does.
    void open_pause(bool may_restart);
    void close() { open_ = false; }
    bool is_open() const { return open_; }
    /// Someone switched it without the menu.
    void set_fullscreen(bool fullscreen);

    std::optional<Action> update(const input::InputState& input, glm::uvec2 window_px);

    const FlightPlan& plan() const { return plan_; }
    const Settings& settings() const { return settings_; }

    /// Whether image() would differ from the last time it was asked for.
    bool changed() const { return changed_; }
    core::Image image(glm::uvec2 window_px);
    /// Where the image belongs: in the middle of the window.
    glm::ivec2 left_top_px(glm::uvec2 window_px) const;

private:
    enum class Page { kLaunch, kAirports, kLoading, kPause, kKeys };
    enum class Item {
        kAirport,
        kAircraft,
        kStart,
        kTime,
        kQuality,
        kVolume,
        kFullscreen,
        kFly,
        kResume,
        kRestart,
        kLeaveFlight,
        kKeys,
        kQuit,
        kListed, ///< One airport of the list.
        kBack,
    };
    /// Lengths in heights of a capital, from the top of the picture.
    struct Line {
        Item item = Item::kBack;
        float top = 0.0F;
        float height = 0.0F;
        std::size_t airport = 0; ///< For kListed.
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
    /// The line of small print at the bottom.
    std::string note(Item selected) const;
    const AircraftChoice& chosen_aircraft() const;
    std::size_t chosen_airport() const;

    glm::uvec2 size_px(glm::uvec2 window_px, const Layout& layout) const;
    /// The index of the line under a point of the window.
    std::optional<std::size_t> line_at(glm::vec2 window_position_px, glm::uvec2 window_px,
                                       const Layout& layout) const;
    std::optional<Action> activate(const Line& line);
    std::optional<Action> change(Item item, int direction);
    std::optional<Action> go_back();

    Settings settings_;
    FlightPlan plan_;
    std::vector<world::Airfield> airports_;
    std::vector<AircraftChoice> aircraft_;
    bool open_ = false;
    bool may_restart_ = true;
    Page page_ = Page::kLaunch;
    Page main_page_ = Page::kLaunch; ///< Where the list and the keys lead back to.
    std::string loading_;
    std::size_t selected_ = 0;
    glm::vec2 pointer_px_{-1.0F};
    bool changed_ = true;
};

} // namespace circuit::game

#include "game/menu.h"

#include "game/hud.h"
#include "game/text_canvas.h"
#include "world/airport_layout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <glm/common.hpp>
#include <glm/trigonometric.hpp>
#include <string_view>
#include <utility>

namespace circuit::game {
namespace {

using input::Key;

constexpr TextColor kGlass{0.03F, 0.06F, 0.09F, 0.85F};
constexpr TextColor kTitle{0.55F, 0.85F, 0.92F, 1.0F};
constexpr TextColor kText{0.95F, 0.97F, 1.0F, 1.0F};
constexpr TextColor kFaint{0.65F, 0.72F, 0.78F, 1.0F};
constexpr TextColor kSelected{0.16F, 0.42F, 0.55F, 0.9F};

// All in heights of a capital.
constexpr float kMargin = 1.6F;
constexpr float kLine = 2.3F;
constexpr float kWidth = 42.0F;
constexpr float kHeading = 4.2F; ///< The title and the space below it.
constexpr float kGroupGap = 1.1F;
constexpr float kDenseLine = 1.75F; ///< Of the keys and the airports.
constexpr float kNote = 2.2F;

struct TimeOfDay {
    std::string_view name;
    std::chrono::minutes time;
};
// The sun sets at 18:00, as `--help` says. In the order of the day.
constexpr std::array<TimeOfDay, 6> kTimes{{
    {"Morning", std::chrono::minutes(7 * 60)},
    {"Noon", std::chrono::minutes(12 * 60)},
    {"Afternoon", kDefaultLocalTime},
    {"Sunset", std::chrono::minutes(17 * 60 + 45)},
    {"Dusk", std::chrono::minutes(18 * 60 + 30)},
    {"Night", std::chrono::minutes(21 * 60)},
}};

constexpr std::array<std::pair<std::string_view, std::string_view>, 17> kKeys{{
    {"Down, Up", "Nose up, nose down"},
    {"Left, Right", "Roll"},
    {"Z, X", "Rudder and nose wheel"},
    {"= and -", "Throttle up and down"},
    {"] and [", "Flaps down and up"},
    {"G", "Landing gear"},
    {"B", "Brakes"},
    {"T", "Call the tower"},
    {"M, Shift M", "Map, and its next page"},
    {"1 to 0", "Views; 9 is the cockpit"},
    {"Mouse, wheel", "Look around, closer or farther"},
    {"W A S D Q E, R", "Lean the head in the cockpit, and back"},
    {"Click", "Switches and gear handle in the cockpit"},
    {"H", "Instruments"},
    {"F", "Fullscreen"},
    {"Backspace", "Start again"},
    {"Esc", "Pause and menu"},
}};

/// The next one of `count` choices, from the last to the first.
int next(int index, int direction, int count) {
    return (index + direction + count) % count;
}

std::string_view name_of(rendering::GraphicsQuality quality) {
    switch (quality) {
    case rendering::GraphicsQuality::kLow:
        return "Low";
    case rendering::GraphicsQuality::kBalanced:
        return "Balanced";
    case rendering::GraphicsQuality::kHigh:
        return "High";
    }
    return "";
}

/// As large as the other text, or smaller where the page would not fit.
float capital_px(glm::uvec2 window_px, float height_capitals) {
    const float fits =
        std::min(static_cast<float>(window_px.y) / height_capitals, static_cast<float>(window_px.x) / kWidth);
    return std::min(hud_capital_px(window_px), 0.95F * fits);
}

std::string_view name_of_choice(StartPlace start) {
    switch (start) {
    case StartPlace::kRunway:
        return "On the runway";
    case StartPlace::kStand:
        return "Parked";
    case StartPlace::kAir:
        return "In the air";
    }
    return "";
}

std::string name_of_time(std::chrono::minutes time) {
    const auto named = std::ranges::find(kTimes, time, &TimeOfDay::time);
    const std::string clock = std::format("{:02}:{:02}", time.count() / 60, time.count() % 60);
    return named == kTimes.end() ? clock : std::format("{}, {}", named->name, clock);
}

} // namespace

Menu::Menu(const Settings& settings, FlightPlan plan, std::vector<world::Airfield> airports,
           std::vector<AircraftChoice> aircraft)
    : settings_(settings), plan_(std::move(plan)), airports_(std::move(airports)),
      aircraft_(std::move(aircraft)) {}

void Menu::show(Page page, std::size_t selected) {
    page_ = page;
    selected_ = selected;
    changed_ = true;
}

void Menu::open(Page page) {
    open_ = true;
    main_page_ = page;
    show(page, 0);
}

void Menu::open_launch_screen() {
    open(Page::kLaunch);
}

void Menu::open_loading(std::string_view what) {
    loading_ = what;
    open(Page::kLoading);
}

void Menu::open_pause(bool may_restart) {
    may_restart_ = may_restart;
    open(Page::kPause);
}

void Menu::set_fullscreen(bool fullscreen) {
    changed_ = changed_ || fullscreen != settings_.fullscreen;
    settings_.fullscreen = fullscreen;
}

const AircraftChoice& Menu::chosen_aircraft() const {
    return *std::ranges::find(aircraft_, plan_.aircraft_id, &AircraftChoice::id);
}

std::size_t Menu::chosen_airport() const {
    const auto found = std::ranges::find(airports_, plan_.airport.ident, &world::Airfield::ident);
    return static_cast<std::size_t>(found - airports_.begin());
}

Menu::Layout Menu::layout() const {
    Layout page;
    float top = kMargin + kHeading;
    const auto add = [&](std::initializer_list<Item> items) {
        for (const Item item : items) {
            page.lines.push_back({item, top, kLine, 0});
            top += kLine;
        }
        top += kGroupGap;
    };
    switch (page_) {
    case Page::kLaunch:
        add({Item::kAirport, Item::kAircraft, Item::kStart, Item::kTime});
        add({Item::kQuality, Item::kVolume, Item::kFullscreen});
        add({Item::kFly});
        add({Item::kKeys, Item::kQuit});
        break;
    case Page::kPause:
        add({Item::kResume});
        if (may_restart_) {
            top -= kGroupGap;
            add({Item::kRestart, Item::kLeaveFlight});
        }
        add({Item::kVolume, Item::kFullscreen});
        add({Item::kKeys, Item::kQuit});
        break;
    case Page::kAirports:
        for (std::size_t i = 0; i < airports_.size(); ++i) {
            page.lines.push_back({Item::kListed, top, kDenseLine, i});
            top += kDenseLine;
        }
        top += kGroupGap;
        add({Item::kBack});
        break;
    case Page::kKeys:
        top += kDenseLine * static_cast<float>(kKeys.size()) + kGroupGap;
        add({Item::kBack});
        break;
    case Page::kLoading:
        top += 3.0F * kLine;
        break;
    }
    page.height = top + (page_ == Page::kLoading ? 0.0F : kNote) + kMargin / 2.0F;
    return page;
}

std::string Menu::title() const {
    switch (page_) {
    case Page::kLaunch:
        return "Circuit";
    case Page::kAirports:
        return "Airports";
    case Page::kLoading:
        return plan_.airport.name;
    case Page::kPause:
        return "Paused";
    case Page::kKeys:
        return "Keys";
    }
    return {};
}

std::string Menu::label(const Line& line) const {
    switch (line.item) {
    case Item::kAirport:
        return "Airport";
    case Item::kAircraft:
        return "Aircraft";
    case Item::kStart:
        return "Start";
    case Item::kTime:
        return "Time of day";
    case Item::kQuality:
        return "Graphics";
    case Item::kVolume:
        return "Sound";
    case Item::kFullscreen:
        return "Fullscreen";
    case Item::kFly:
        return "Fly";
    case Item::kResume:
        return "Continue the flight";
    case Item::kRestart:
        return "Start again";
    case Item::kLeaveFlight:
        return "Leave the flight";
    case Item::kKeys:
        return "Keys";
    case Item::kQuit:
        return "Quit";
    case Item::kListed:
        return airports_.at(line.airport).name;
    case Item::kBack:
        return "Back";
    }
    return {};
}

std::string Menu::value(const Line& line) const {
    switch (line.item) {
    case Item::kAirport:
        return plan_.airport.name;
    case Item::kAircraft:
        return chosen_aircraft().name;
    case Item::kStart:
        return std::string(name_of_choice(plan_.start));
    case Item::kTime:
        return name_of_time(plan_.local_time);
    case Item::kVolume:
        return settings_.volume > 0.0 ? std::format("{:.0f}%", settings_.volume * 100.0) : "Off";
    case Item::kQuality:
        return std::string(name_of(settings_.quality));
    case Item::kFullscreen:
        return settings_.fullscreen ? "On" : "Off";
    case Item::kListed: {
        const world::Airfield& airport = airports_.at(line.airport);
        return std::format("{}   {:.0f} m", airport.ident, airport.length_m);
    }
    case Item::kFly:
    case Item::kResume:
    case Item::kRestart:
    case Item::kLeaveFlight:
    case Item::kKeys:
    case Item::kQuit:
    case Item::kBack:
        break;
    }
    return {};
}

std::string Menu::note(Item selected) const {
    if (page_ == Page::kLaunch && !chosen_aircraft().has_model) {
        return "This aircraft has no 3D model yet, so it cannot be flown";
    }
    if (selected == Item::kAirport) {
        const world::Airfield& airport = plan_.airport;
        return std::format("{}, runway {}/{}, {:.0f} m long. Enter lists all airports", airport.ident,
                           world::runway_designator(airport), world::runway_designator(airport, true),
                           airport.length_m);
    }
    return "Arrow keys and Enter, or the mouse";
}

std::optional<Menu::Action> Menu::go_back() {
    const Item from = page_ == Page::kAirports ? Item::kAirport : Item::kKeys;
    show(main_page_, 0);
    const std::vector<Line> lines = layout().lines;
    selected_ = static_cast<std::size_t>(std::ranges::find(lines, from, &Line::item) - lines.begin());
    return std::nullopt;
}

std::optional<Menu::Action> Menu::activate(const Line& line) {
    switch (line.item) {
    case Item::kAirport:
        show(Page::kAirports, chosen_airport());
        return std::nullopt;
    case Item::kListed:
        plan_.airport = airports_.at(line.airport);
        return go_back();
    case Item::kFly:
        return chosen_aircraft().has_model ? std::optional(Action::kFly) : std::nullopt;
    case Item::kResume:
        return Action::kResume;
    case Item::kRestart:
        return Action::kRestart;
    case Item::kLeaveFlight:
        return Action::kLeaveFlight;
    case Item::kKeys:
        show(Page::kKeys, 0);
        return std::nullopt;
    case Item::kBack:
        return go_back();
    case Item::kQuit:
        return Action::kQuit;
    case Item::kAircraft:
    case Item::kStart:
    case Item::kTime:
    case Item::kVolume:
    case Item::kQuality:
    case Item::kFullscreen:
        return change(line.item, 1);
    }
    return std::nullopt;
}

std::optional<Menu::Action> Menu::change(Item item, int direction) {
    switch (item) {
    case Item::kAirport: {
        const int index =
            next(static_cast<int>(chosen_airport()), direction, static_cast<int>(airports_.size()));
        plan_.airport = airports_.at(static_cast<std::size_t>(index));
        break;
    }
    case Item::kAircraft: {
        const auto at = std::ranges::find(aircraft_, plan_.aircraft_id, &AircraftChoice::id);
        const int index =
            next(static_cast<int>(at - aircraft_.begin()), direction, static_cast<int>(aircraft_.size()));
        plan_.aircraft_id = aircraft_.at(static_cast<std::size_t>(index)).id;
        break;
    }
    case Item::kStart:
        plan_.start = static_cast<StartPlace>(next(static_cast<int>(plan_.start), direction, 3));
        break;
    case Item::kTime: {
        // From a time that is not in the list, to the next one that is.
        constexpr int kCount = static_cast<int>(kTimes.size());
        const auto later = std::ranges::upper_bound(kTimes, plan_.local_time, {}, &TimeOfDay::time);
        const auto from = std::ranges::lower_bound(kTimes, plan_.local_time, {}, &TimeOfDay::time);
        const int index = direction > 0 ? static_cast<int>(later - kTimes.begin()) % kCount
                                        : next(static_cast<int>(from - kTimes.begin()), -1, kCount);
        plan_.local_time = kTimes.at(static_cast<std::size_t>(index)).time;
        break;
    }
    case Item::kVolume: {
        // Tenths. After the loudest comes silence, so that a mouse reaches everything too.
        const int tenths = static_cast<int>(std::lround(settings_.volume * 10.0));
        settings_.volume = next(tenths, direction, 11) / 10.0;
        return Action::kVolume;
    }
    case Item::kQuality:
        settings_.quality =
            static_cast<rendering::GraphicsQuality>(next(static_cast<int>(settings_.quality), direction, 3));
        break;
    case Item::kFullscreen:
        settings_.fullscreen = !settings_.fullscreen;
        return Action::kFullscreen;
    case Item::kFly:
    case Item::kResume:
    case Item::kRestart:
    case Item::kLeaveFlight:
    case Item::kKeys:
    case Item::kQuit:
    case Item::kListed:
    case Item::kBack:
        break;
    }
    return std::nullopt;
}

std::optional<Menu::Action> Menu::update(const input::InputState& input, glm::uvec2 window_px) {
    const Layout page = layout();
    const std::vector<Line>& lines = page.lines;
    if (lines.empty()) {
        return std::nullopt;
    }
    const auto pressed = [&input](std::initializer_list<Key> keys) {
        return std::ranges::any_of(keys, [&input](Key key) { return input.pressed(key); });
    };
    // A resting mouse does not take the selection back from the keyboard.
    const auto hovered = line_at(input.pointer_px(), window_px, page);
    if (hovered && input.pointer_px() != pointer_px_ && *hovered != selected_) {
        selected_ = *hovered;
        changed_ = true;
    }
    pointer_px_ = input.pointer_px();

    if (pressed({Key::kEscape})) {
        if (page_ != main_page_) {
            return go_back();
        }
        return page_ == Page::kPause ? std::optional(Action::kResume) : std::nullopt;
    }
    const int count = static_cast<int>(lines.size());
    const int step = (pressed({Key::kDown, Key::kS}) ? 1 : 0) - (pressed({Key::kUp, Key::kW}) ? 1 : 0);
    if (step != 0) {
        selected_ = static_cast<std::size_t>(next(static_cast<int>(selected_), step, count));
        changed_ = true;
    }
    const Line& line = lines.at(selected_);
    const int turn = (pressed({Key::kRight, Key::kD}) ? 1 : 0) - (pressed({Key::kLeft, Key::kA}) ? 1 : 0);
    if (turn != 0) {
        changed_ = true;
        return change(line.item, turn);
    }
    if (pressed({Key::kEnter, Key::kSpace})) {
        changed_ = true;
        return activate(line);
    }
    if (input.clicked() && hovered) {
        selected_ = *hovered;
        changed_ = true;
        return activate(lines.at(*hovered));
    }
    return std::nullopt;
}

glm::uvec2 Menu::size_px(glm::uvec2 window_px, const Layout& layout) const {
    const float capital = capital_px(window_px, layout.height);
    return glm::uvec2(glm::round(glm::vec2(kWidth, layout.height) * capital));
}

glm::ivec2 Menu::left_top_px(glm::uvec2 window_px) const {
    return (glm::ivec2(window_px) - glm::ivec2(size_px(window_px, layout()))) / 2;
}

std::optional<std::size_t> Menu::line_at(glm::vec2 window_position_px, glm::uvec2 window_px,
                                         const Layout& layout) const {
    const glm::vec2 size(size_px(window_px, layout));
    const glm::vec2 inside = window_position_px - (glm::vec2(window_px) - size) / 2.0F;
    if (inside.x < 0.0F || inside.x >= size.x) {
        return std::nullopt;
    }
    const float y = inside.y / size.x * kWidth;
    const auto found = std::ranges::find_if(
        layout.lines, [y](const Line& line) { return y >= line.top && y < line.top + line.height; });
    if (found == layout.lines.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(found - layout.lines.begin());
}

core::Image Menu::image(glm::uvec2 window_px) {
    changed_ = false;
    const Layout page = layout();
    const glm::uvec2 size = size_px(window_px, page);
    const float capital = static_cast<float>(size.x) / kWidth;
    const float left = kMargin * capital;
    const float right = static_cast<float>(size.x) - left;
    TextCanvas canvas(size);
    canvas.fill({0.0F, 0.0F}, size, kGlass);
    canvas.write({left, left}, 1.8F * capital, title(), kTitle);
    const float below_title = (kMargin + kHeading) * capital;
    if (page_ == Page::kKeys) {
        float top = below_title;
        for (const auto& [key, meaning] : kKeys) {
            canvas.write({left, top}, 0.9F * capital, key, kTitle);
            canvas.write({13.0F * capital, top}, 0.9F * capital, meaning, kText);
            top += kDenseLine * capital;
        }
    }
    if (page_ == Page::kLoading) {
        canvas.write({left, below_title}, capital, chosen_aircraft().name, kText);
        canvas.write({left, below_title + kLine * capital}, capital,
                     std::format("{}, {}", name_of_choice(plan_.start), name_of_time(plan_.local_time)),
                     kText);
        canvas.write({left, below_title + 2.0F * kLine * capital}, capital,
                     std::format("Loading {} ...", loading_), kFaint);
        return canvas.image();
    }
    for (std::size_t i = 0; i < page.lines.size(); ++i) {
        const Line& line = page.lines[i];
        const bool selected = i == selected_;
        if (selected) {
            canvas.fill({0.6F * capital, line.top * capital},
                        {static_cast<float>(size.x) - 0.6F * capital, (line.top + line.height) * capital},
                        kSelected);
        }
        const float text_top = (line.top + (line.height - 1.0F) / 2.0F) * capital;
        const TextColor& color = line.item != Item::kFly       ? kText
                                 : chosen_aircraft().has_model ? kTitle
                                                               : kFaint;
        canvas.write({left, text_top}, capital, label(line), color);
        if (std::string chosen = value(line); !chosen.empty()) {
            if (selected && line.item != Item::kListed) {
                chosen = std::format("<  {}  >", chosen);
            }
            canvas.write({right - text_width_px(chosen, capital), text_top}, capital, chosen, kText);
        }
    }
    canvas.write({left, (page.height - kMargin / 2.0F - kNote + 0.5F) * capital}, 0.8F * capital,
                 note(page.lines.at(selected_).item), kFaint);
    return canvas.image();
}

} // namespace circuit::game

#include "game/menu.h"

#include "game/command_line.h"
#include "game/hud.h"
#include "game/text_canvas.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <glm/common.hpp>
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
constexpr float kWidth = 34.0F;
constexpr float kHeading = 4.2F; ///< The title and the space below it.
constexpr float kKeyLine = 1.75F;
constexpr float kFootnote = 2.2F;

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

constexpr std::array<std::pair<std::string_view, std::string_view>, 14> kKeys{{
    {"Down, Up", "Nose up, nose down"},
    {"Left, Right", "Roll"},
    {"Z, X", "Rudder and nose wheel"},
    {"= and -", "Throttle up and down"},
    {"] and [", "Flaps down and up"},
    {"G", "Landing gear"},
    {"B", "Brakes"},
    {"T", "Call the tower"},
    {"1 to 0", "Views; 9 is the cockpit"},
    {"Mouse, wheel", "Look around, closer or farther"},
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

} // namespace

Menu::Menu(const Settings& settings, StartPlace start, std::chrono::minutes local_time)
    : settings_(settings), start_(start), local_time_(local_time) {}

void Menu::open(bool in_flight, bool may_restart) {
    open_ = true;
    in_flight_ = in_flight;
    may_restart_ = may_restart;
    page_ = Page::kMain;
    selected_ = 0;
    changed_ = true;
}

void Menu::set_fullscreen(bool fullscreen) {
    changed_ = changed_ || fullscreen != settings_.fullscreen;
    settings_.fullscreen = fullscreen;
}

std::vector<Menu::Item> Menu::items() const {
    if (page_ == Page::kKeys) {
        return {Item::kBack};
    }
    std::vector<Item> items{Item::kResume, Item::kFly,     Item::kStart,      Item::kTime, Item::kKeys,
                            Item::kVolume, Item::kQuality, Item::kFullscreen, Item::kQuit};
    std::erase_if(items, [this](Item item) {
        const bool chooses_flight = item == Item::kFly || item == Item::kStart || item == Item::kTime;
        return (item == Item::kResume && !in_flight_) || (chooses_flight && !may_restart_);
    });
    return items;
}

std::string Menu::label(Item item) const {
    switch (item) {
    case Item::kResume:
        return "Continue the flight";
    case Item::kFly:
        return in_flight_ ? "New flight" : "Fly";
    case Item::kStart:
        return "   Start";
    case Item::kTime:
        return "   Time of day";
    case Item::kVolume:
        return "Sound";
    case Item::kQuality:
        return "Graphics (next launch)";
    case Item::kFullscreen:
        return "Fullscreen";
    case Item::kKeys:
        return "Keys";
    case Item::kQuit:
        return "Quit";
    case Item::kBack:
        return "Back";
    }
    return {};
}

std::string Menu::value(Item item) const {
    switch (item) {
    case Item::kStart:
        switch (start_) {
        case StartPlace::kRunway:
            return "On the runway";
        case StartPlace::kStand:
            return "Parked";
        case StartPlace::kAir:
            return "In the air";
        }
        return {};
    case Item::kTime: {
        const auto named = std::ranges::find(kTimes, local_time_, &TimeOfDay::time);
        const std::string clock =
            std::format("{:02}:{:02}", local_time_.count() / 60, local_time_.count() % 60);
        return named == kTimes.end() ? clock : std::format("{}, {}", named->name, clock);
    }
    case Item::kVolume:
        return settings_.volume > 0.0 ? std::format("{:.0f}%", settings_.volume * 100.0) : "Off";
    case Item::kQuality:
        return std::string(name_of(settings_.quality));
    case Item::kFullscreen:
        return settings_.fullscreen ? "On" : "Off";
    case Item::kResume:
    case Item::kFly:
    case Item::kKeys:
    case Item::kQuit:
    case Item::kBack:
        break;
    }
    return {};
}

std::optional<Menu::Action> Menu::activate(Item item) {
    switch (item) {
    case Item::kResume:
        return Action::kResume;
    case Item::kFly:
        return Action::kNewFlight;
    case Item::kKeys:
        page_ = Page::kKeys;
        selected_ = 0;
        return std::nullopt;
    case Item::kBack: {
        page_ = Page::kMain;
        const std::vector<Item> main = items();
        selected_ = static_cast<std::size_t>(std::ranges::find(main, Item::kKeys) - main.begin());
        return std::nullopt;
    }
    case Item::kQuit:
        return Action::kQuit;
    case Item::kStart:
    case Item::kTime:
    case Item::kVolume:
    case Item::kQuality:
    case Item::kFullscreen:
        return change(item, 1);
    }
    return std::nullopt;
}

std::optional<Menu::Action> Menu::change(Item item, int direction) {
    switch (item) {
    case Item::kStart:
        start_ = static_cast<StartPlace>(next(static_cast<int>(start_), direction, 3));
        break;
    case Item::kTime: {
        // From a time that is not in the list, to the next one that is.
        constexpr int kCount = static_cast<int>(kTimes.size());
        const auto later = std::ranges::upper_bound(kTimes, local_time_, {}, &TimeOfDay::time);
        const auto from = std::ranges::lower_bound(kTimes, local_time_, {}, &TimeOfDay::time);
        const int index = direction > 0 ? static_cast<int>(later - kTimes.begin()) % kCount
                                        : next(static_cast<int>(from - kTimes.begin()), -1, kCount);
        local_time_ = kTimes.at(static_cast<std::size_t>(index)).time;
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
    case Item::kResume:
    case Item::kFly:
    case Item::kKeys:
    case Item::kQuit:
    case Item::kBack:
        break;
    }
    return std::nullopt;
}

std::optional<Menu::Action> Menu::update(const input::InputState& input, glm::uvec2 window_px) {
    const std::vector<Item> lines = items();
    const auto pressed = [&input](std::initializer_list<Key> keys) {
        return std::ranges::any_of(keys, [&input](Key key) { return input.pressed(key); });
    };
    // A resting mouse does not take the selection back from the keyboard.
    const auto hovered = line_at(input.pointer_px(), window_px);
    if (hovered && input.pointer_px() != pointer_px_ && *hovered != selected_) {
        selected_ = *hovered;
        changed_ = true;
    }
    pointer_px_ = input.pointer_px();

    if (pressed({Key::kEscape})) {
        changed_ = true;
        if (page_ == Page::kKeys) {
            return activate(Item::kBack);
        }
        return in_flight_ ? std::optional(Action::kResume) : std::nullopt;
    }
    const int count = static_cast<int>(lines.size());
    const int step = (pressed({Key::kDown, Key::kS}) ? 1 : 0) - (pressed({Key::kUp, Key::kW}) ? 1 : 0);
    if (step != 0) {
        selected_ = static_cast<std::size_t>(next(static_cast<int>(selected_), step, count));
        changed_ = true;
    }
    const Item item = lines.at(selected_);
    const int turn = (pressed({Key::kRight, Key::kD}) ? 1 : 0) - (pressed({Key::kLeft, Key::kA}) ? 1 : 0);
    if (turn != 0) {
        changed_ = true;
        return change(item, turn);
    }
    if (pressed({Key::kEnter, Key::kSpace})) {
        changed_ = true;
        return activate(item);
    }
    if (input.clicked() && hovered) {
        selected_ = *hovered;
        changed_ = true;
        return activate(lines.at(*hovered));
    }
    return std::nullopt;
}

glm::uvec2 Menu::size_px(glm::uvec2 window_px) const {
    float height = 2.0F * kMargin + kHeading + kLine * static_cast<float>(items().size());
    height += page_ == Page::kKeys ? kKeyLine * static_cast<float>(kKeys.size()) + 1.0F : kFootnote;
    const float capital = capital_px(window_px, height);
    return glm::uvec2(glm::round(glm::vec2(kWidth, height) * capital));
}

glm::ivec2 Menu::left_top_px(glm::uvec2 window_px) const {
    return (glm::ivec2(window_px) - glm::ivec2(size_px(window_px))) / 2;
}

std::optional<std::size_t> Menu::line_at(glm::vec2 window_position_px, glm::uvec2 window_px) const {
    const glm::vec2 size(size_px(window_px));
    const float capital = size.x / kWidth;
    const glm::vec2 inside = window_position_px - glm::vec2(left_top_px(window_px));
    const float before = kMargin + kHeading +
                         (page_ == Page::kKeys ? kKeyLine * static_cast<float>(kKeys.size()) + 1.0F : 0.0F);
    const float line = std::floor((inside.y / capital - before) / kLine);
    if (inside.x < 0.0F || inside.x >= size.x || line < 0.0F || line >= static_cast<float>(items().size())) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(line);
}

core::Image Menu::image(glm::uvec2 window_px) {
    changed_ = false;
    const glm::uvec2 size = size_px(window_px);
    const float capital = static_cast<float>(size.x) / kWidth;
    const float right = static_cast<float>(size.x) - kMargin * capital;
    TextCanvas canvas(size);
    canvas.fill({0.0F, 0.0F}, size, kGlass);
    float top = kMargin * capital;
    canvas.write({kMargin * capital, top}, 1.8F * capital,
                 page_ == Page::kKeys ? "Keys"
                 : in_flight_         ? "Paused"
                                      : "Circuit",
                 kTitle);
    top += kHeading * capital;
    if (page_ == Page::kKeys) {
        for (const auto& [key, meaning] : kKeys) {
            canvas.write({kMargin * capital, top}, 0.9F * capital, key, kTitle);
            canvas.write({11.0F * capital, top}, 0.9F * capital, meaning, kText);
            top += kKeyLine * capital;
        }
        top += capital;
    }
    const std::vector<Item> lines = items();
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i == selected_) {
            canvas.fill({0.6F * capital, top},
                        {static_cast<float>(size.x) - 0.6F * capital, top + kLine * capital}, kSelected);
        }
        const float text_top = top + (kLine - 1.0F) / 2.0F * capital;
        canvas.write({kMargin * capital, text_top}, capital, label(lines[i]), kText);
        if (std::string chosen = value(lines[i]); !chosen.empty()) {
            if (i == selected_) {
                chosen = std::format("<  {}  >", chosen);
            }
            canvas.write({right - text_width_px(chosen, capital), text_top}, capital, chosen, kText);
        }
        top += kLine * capital;
    }
    if (page_ == Page::kMain) {
        canvas.write({kMargin * capital, top + 1.2F * capital}, 0.8F * capital,
                     "Arrow keys and Enter, or the mouse", kFaint);
    }
    return canvas.image();
}

} // namespace circuit::game

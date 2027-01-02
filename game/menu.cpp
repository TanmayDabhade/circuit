#include "game/menu.h"

#include "game/hud.h"
#include "game/symbols.h"
#include "game/text_canvas.h"
#include "game/theme.h"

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

using namespace theme;

using input::Key;

constexpr float kMargin = 1.6F;
constexpr float kLine = 2.3F;
constexpr float kWidth = 42.0F;
constexpr float kHeading = 4.2F; ///< The title and the space below it.
constexpr float kGroupGap = 1.1F;
constexpr glm::vec2 kControlsPage{64.0F, 46.0F};
constexpr float kNote = 2.2F;

/// The next one of `count` choices, from the last to the first.
int next(int index, int direction, int count) {
    return (index + direction + count) % count;
}

/// As large as the other text, or smaller where the page would not fit.
float capital_px(glm::uvec2 window_px, float height_capitals) {
    const float fits =
        std::min(static_cast<float>(window_px.y) / height_capitals, static_cast<float>(window_px.x) / kWidth);
    return std::min(hud_capital_px(window_px), 0.95F * fits);
}

} // namespace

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

void Menu::open_loading(std::string_view title, std::vector<std::string> lines) {
    loading_title_ = title;
    loading_lines_ = std::move(lines);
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

Menu::Layout Menu::layout() const {
    Layout page;
    float top = kMargin + kHeading;
    const auto add = [&](std::initializer_list<Item> items) {
        for (const Item item : items) {
            page.lines.push_back({item, top, kLine});
            top += kLine;
        }
        top += kGroupGap;
    };
    switch (page_) {
    case Page::kPause:
        add({Item::kResume});
        if (may_restart_) {
            top -= kGroupGap;
            add({Item::kRestart, Item::kLeaveFlight});
        }
        add({Item::kVolume, Item::kFullscreen});
        add({Item::kKeys, Item::kQuit});
        break;
    case Page::kKeys:
        break; // It has a page of its own.
    case Page::kLoading:
        top += 3.0F * kLine;
        break;
    }
    page.height = top + (page_ == Page::kLoading ? 0.0F : kNote) + kMargin / 2.0F;
    return page;
}

std::string Menu::title() const {
    switch (page_) {
    case Page::kLoading:
        return loading_title_;
    case Page::kPause:
        return "Paused";
    case Page::kKeys:
        return "Controls";
    }
    return {};
}

std::string Menu::label(const Line& line) const {
    switch (line.item) {
    case Item::kVolume:
        return "Sound";
    case Item::kFullscreen:
        return "Fullscreen";
    case Item::kResume:
        return "Continue the flight";
    case Item::kRestart:
        return "Start again";
    case Item::kLeaveFlight:
        return "Leave the flight";
    case Item::kKeys:
        return "Controls";
    case Item::kQuit:
        return "Quit";
    case Item::kBack:
        return "Back";
    }
    return {};
}

std::string Menu::value(const Line& line) const {
    switch (line.item) {
    case Item::kVolume:
        return settings_.volume > 0.0 ? std::format("{:.0f}%", settings_.volume * 100.0) : "Off";
    case Item::kFullscreen:
        return settings_.fullscreen ? "On" : "Off";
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

std::optional<Menu::Action> Menu::go_back() {
    show(main_page_, 0);
    const std::vector<Line> lines = layout().lines;
    selected_ = static_cast<std::size_t>(std::ranges::find(lines, Item::kKeys, &Line::item) - lines.begin());
    return std::nullopt;
}

std::optional<Menu::Action> Menu::activate(const Line& line) {
    switch (line.item) {
    case Item::kResume:
        return Action::kResume;
    case Item::kRestart:
        return Action::kRestart;
    case Item::kLeaveFlight:
        return Action::kLeaveFlight;
    case Item::kKeys:
        controls_.reset();
        show(Page::kKeys, 0);
        return std::nullopt;
    case Item::kBack:
        return go_back();
    case Item::kQuit:
        return Action::kQuit;
    case Item::kVolume:
    case Item::kFullscreen:
        return change(line.item, 1);
    }
    return std::nullopt;
}

std::optional<Menu::Action> Menu::change(Item item, int direction) {
    switch (item) {
    case Item::kVolume: {
        // Tenths. After the loudest comes silence, so that a mouse reaches everything too.
        const int tenths = static_cast<int>(std::lround(settings_.volume * 10.0));
        settings_.volume = next(tenths, direction, 11) / 10.0;
        return Action::kVolume;
    }
    case Item::kFullscreen:
        settings_.fullscreen = !settings_.fullscreen;
        return Action::kFullscreen;
    case Item::kResume:
    case Item::kRestart:
    case Item::kLeaveFlight:
    case Item::kKeys:
    case Item::kQuit:
    case Item::kBack:
        break;
    }
    return std::nullopt;
}

std::optional<Menu::Action> Menu::update(const input::InputState& input, glm::uvec2 window_px) {
    if (page_ == Page::kKeys) {
        if (controls_.update(input, settings_.controls) == ControlsPage::Result::kBack) {
            return go_back();
        }
        changed_ = changed_ || !(controls_panel(window_px) == controls_shown_);
        return std::nullopt;
    }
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

glm::uvec2 Menu::controls_size_px(glm::uvec2 window_px) const {
    const glm::vec2 window(window_px);
    const float capital = std::min(
        {hud_capital_px(window_px), 0.95F * window.x / kControlsPage.x, 0.95F * window.y / kControlsPage.y});
    return glm::uvec2(glm::round(kControlsPage * capital));
}

UiPanel Menu::controls_panel(glm::uvec2 window_px) {
    const glm::uvec2 size = controls_size_px(window_px);
    const float capital = static_cast<float>(size.x) / kControlsPage.x;
    UiPanel page = controls_.panel(left_top_px(window_px), size, capital, settings_.controls);
    UiPanel glass;
    glass.fill_round({0.0F, 0.0F}, size, 0.6F * capital, kGlass);
    page.elements.insert(page.elements.begin(), glass.elements.begin(), glass.elements.end());
    return page;
}

glm::uvec2 Menu::size_px(glm::uvec2 window_px, const Layout& layout) const {
    if (page_ == Page::kKeys) {
        return controls_size_px(window_px);
    }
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
    if (page_ == Page::kKeys) {
        controls_shown_ = controls_panel(window_px);
        return paint(controls_shown_);
    }
    const Layout page = layout();
    const glm::uvec2 size = size_px(window_px, page);
    const float capital = static_cast<float>(size.x) / kWidth;
    const float left = kMargin * capital;
    const float right = static_cast<float>(size.x) - left;
    TextCanvas canvas(size);
    canvas.fill_round({0.0F, 0.0F}, size, 0.6F * capital, kGlass);
    canvas.print({left, left}, 1.8F * capital, title(), kText, Weight::kStrong);
    const float below_title = (kMargin + kHeading) * capital;
    if (page_ == Page::kLoading) {
        float top = below_title;
        for (const std::string& line : loading_lines_) {
            canvas.print({left, top}, capital, line, &line == &loading_lines_.back() ? kQuiet : kText);
            top += kLine * capital;
        }
        return canvas.image();
    }
    for (std::size_t i = 0; i < page.lines.size(); ++i) {
        const Line& line = page.lines[i];
        const bool selected = i == selected_;
        if (selected) {
            canvas.fill_round(
                {0.6F * capital, line.top * capital},
                {static_cast<float>(size.x) - 0.6F * capital, (line.top + line.height) * capital},
                0.4F * capital, kFocus);
        }
        const float text_top = (line.top + (line.height - 1.0F) / 2.0F) * capital;
        canvas.print({left, text_top}, capital, label(line), selected ? kText : kQuiet,
                     selected ? Weight::kStrong : Weight::kRegular);
        if (std::string chosen = value(line); !chosen.empty()) {
            const float middle = (line.top + line.height / 2.0F) * capital;
            const float width = print_width_px(chosen, capital);
            if (selected) {
                draw(canvas, Symbol::kBack, {right - width - 2.2F * capital, middle}, capital, kText);
                draw(canvas, Symbol::kOnward, {right - 0.3F * capital, middle}, capital, kText);
            }
            canvas.print({right - width - 1.25F * capital, text_top}, capital, chosen, kText);
        }
    }
    canvas.print({left, (page.height - kMargin / 2.0F - kNote + 0.5F) * capital}, 0.8F * capital,
                 "Arrow keys and Enter, or the mouse", kQuiet);
    return canvas.image();
}

} // namespace circuit::game

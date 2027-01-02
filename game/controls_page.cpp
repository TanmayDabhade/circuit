#include "game/controls_page.h"

#include "game/theme.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>

namespace circuit::game {
namespace {

using namespace theme;
using input::Key;

/// Lengths in heights of a capital.
constexpr float kInset = 1.6F;
constexpr float kTop = 6.4F; ///< The title and the names of the columns.
constexpr float kBottom = 3.4F;
constexpr float kRow = 2.1F;
constexpr float kScrollBar = 0.35F;
/// Where the columns begin, as parts of the width; the names of the actions are before them.
constexpr std::array<float, kControlColumns + 1> kColumns{0.46F, 0.64F, 0.81F, 0.975F};
constexpr std::array<std::string_view, kControlColumns> kColumnNames{"Keyboard", "Gamepad", "Joystick"};

constexpr std::string_view kHelp = "Choose a line, then press the key or button for it";
constexpr std::string_view kListening = "Esc leaves it as it was. Delete takes the button away";

/// Its key cannot be changed, or a player could lose the way back.
bool action_keeps_menu(std::size_t action) {
    return control_actions()[action].key == Key::kEscape;
}

} // namespace

ControlsPage::ControlsPage(bool with_back) : status_(kHelp) {
    std::string_view group;
    const auto actions = control_actions();
    for (std::size_t i = 0; i < actions.size(); ++i) {
        if (actions[i].group != group) {
            group = actions[i].group;
            rows_.push_back({Kind::kGroup, i});
        }
        rows_.push_back({Kind::kAction, i});
    }
    rows_.push_back({Kind::kDefaults, 0});
    if (with_back) {
        rows_.push_back({Kind::kBack, 0});
    }
}

void ControlsPage::reset() {
    listening_ = sure_ = false;
    status_ = kHelp;
}

std::size_t ControlsPage::rows_shown() const {
    const float room = static_cast<float>(size_px_.y) / capital_px_ - kTop - kBottom;
    return std::clamp(static_cast<std::size_t>(std::max(room / kRow, 1.0F)), std::size_t{1}, rows_.size());
}

std::optional<ControlsPage::Place> ControlsPage::place_at(glm::vec2 window_px) const {
    const glm::vec2 inside = window_px - glm::vec2(left_top_px_);
    const float y = inside.y / capital_px_ - kTop;
    const float x = inside.x / static_cast<float>(size_px_.x);
    if (x < 0.0F || x >= 1.0F || y < 0.0F) {
        return std::nullopt;
    }
    const auto line = static_cast<std::size_t>(y / kRow);
    if (line >= rows_shown() || first_ + line >= rows_.size() || rows_[first_ + line].kind == Kind::kGroup) {
        return std::nullopt;
    }
    std::size_t column = selected_.column; // The name of an action stays in the column.
    for (std::size_t i = 0; i < kControlColumns; ++i) {
        if (x >= kColumns.at(i) && x < kColumns.at(i + 1)) {
            column = i;
        }
    }
    return Place{first_ + line, column};
}

void ControlsPage::select(std::size_t row) {
    sure_ = sure_ && row == selected_.row;
    selected_.row = row;
    // Into view, with the title of its group.
    const std::size_t shown = rows_shown();
    const std::size_t top = row > 0 && rows_[row - 1].kind == Kind::kGroup ? row - 1 : row;
    first_ = std::min(first_, top);
    if (row >= first_ + shown) {
        first_ = row + 1 - shown;
    }
}

void ControlsPage::move(int direction) {
    std::size_t row = selected_.row;
    do {
        row = (row + (direction > 0 ? 1 : rows_.size() - 1)) % rows_.size();
    } while (rows_[row].kind == Kind::kGroup);
    select(row);
}

ControlsPage::Result ControlsPage::press(ControlBindings& bindings) {
    switch (rows_[selected_.row].kind) {
    case Kind::kBack:
        return Result::kBack;
    case Kind::kDefaults:
        sure_ = !sure_;
        if (!sure_) {
            bindings = ControlBindings{};
            status_ = "Everything is as the game came";
            return Result::kChanged;
        }
        return Result::kNothing;
    case Kind::kAction:
        listening_ = true;
        status_ = kListening;
        return Result::kNothing;
    case Kind::kGroup:
        break;
    }
    return Result::kNothing;
}

ControlsPage::Result ControlsPage::listen(const input::InputState& input, ControlBindings& bindings) {
    const std::size_t action = rows_[selected_.row].action;
    const std::string_view name = control_actions()[action].name;
    if (input.clicked()) {
        reset();
        return Result::kNothing;
    }
    for (const input::ButtonChange& change : input.button_changes()) {
        if (!change.down) {
            continue;
        }
        const input::Button button = change.button;
        const std::string pressed = name_of(button);
        const bool keyboard = button.device == input::Button::Device::kKeyboard;
        if (keyboard && pressed == "Esc") {
            reset();
            return Result::kNothing;
        }
        if (keyboard && pressed == "Delete") {
            if (action_keeps_menu(action) && selected_.column == 0) {
                status_ = "Esc always opens the menu";
                listening_ = false;
                return Result::kNothing;
            }
            bindings.clear(action, static_cast<ControlColumn>(selected_.column));
            listening_ = false;
            status_ = std::format("{}: no button here now", name);
            return Result::kChanged;
        }
        if (!can_assign(button) ||
            (column_of(button.device) == ControlColumn::kKeyboard && action_keeps_menu(action))) {
            status_ = std::format("{} cannot be used for this. Press another one, or Esc", pressed);
            return Result::kNothing;
        }
        const auto before = bindings.assign(action, button);
        listening_ = false;
        selected_.column = static_cast<std::size_t>(column_of(button.device));
        status_ = before ? std::format("{} now does this, and no longer: {}", pressed,
                                       control_actions()[*before].name)
                         : std::format("{}: {}", name, pressed);
        return Result::kChanged;
    }
    return Result::kNothing;
}

ControlsPage::Result ControlsPage::update(const input::InputState& input, ControlBindings& bindings) {
    if (listening_) {
        return listen(input, bindings);
    }
    const auto hovered = place_at(input.pointer_px());
    if (hovered && input.pointer_px() != pointer_px_ && !(*hovered == selected_)) {
        sure_ = sure_ && hovered->row == selected_.row;
        selected_ = *hovered;
    }
    pointer_px_ = input.pointer_px();
    if (input.wheel() != 0.0F) {
        const std::size_t last = rows_.size() - rows_shown();
        const auto steps = static_cast<std::size_t>(std::ceil(std::abs(input.wheel()) * 2.0F));
        first_ = input.wheel() > 0.0F ? first_ - std::min(first_, steps) : std::min(first_ + steps, last);
    }
    if (input.pressed(Key::kEscape)) {
        return Result::kBack;
    }
    if (input.pressed(Key::kDown) || input.pressed(Key::kUp)) {
        move(input.pressed(Key::kDown) ? 1 : -1);
    } else if (input.pressed(Key::kRight)) {
        selected_.column = (selected_.column + 1) % kControlColumns;
    } else if (input.pressed(Key::kLeft)) {
        selected_.column = (selected_.column + kControlColumns - 1) % kControlColumns;
    } else if (input.pressed(Key::kEnter) || input.pressed(Key::kSpace)) {
        select(selected_.row);
        return press(bindings);
    } else if (input.clicked() && hovered) {
        selected_ = *hovered;
        return press(bindings);
    }
    return Result::kNothing;
}

UiPanel ControlsPage::panel(glm::ivec2 left_top_px, glm::uvec2 size_px, float capital_px,
                            const ControlBindings& bindings) {
    left_top_px_ = left_top_px;
    size_px_ = size_px;
    capital_px_ = capital_px;
    first_ = std::min(first_, rows_.size() - rows_shown());

    const float c = capital_px;
    const float width = static_cast<float>(size_px.x);
    UiPanel page;
    page.left_top_px = left_top_px;
    page.size_px = size_px;
    page.text({kInset * c, 1.3F * c}, 1.25F * c, "Controls", kText, Weight::kStrong);
    for (std::size_t i = 0; i < kControlColumns; ++i) {
        const float middle = (kColumns.at(i) + kColumns.at(i + 1)) / 2.0F * width;
        page.text_centred({middle, 4.9F * c}, 0.85F * c, kColumnNames.at(i), kQuiet);
    }
    page.fill({kInset * c, std::round((kTop - 0.4F) * c)},
              {width - kInset * c, std::round((kTop - 0.4F) * c) + 1.0F}, kRule);

    for (std::size_t line = 0; line < rows_shown(); ++line) {
        const std::size_t index = first_ + line;
        const Row& row = rows_[index];
        const float top = (kTop + static_cast<float>(line) * kRow) * c;
        const float middle = top + kRow / 2.0F * c;
        const float text_top = middle - 0.45F * c;
        if (row.kind == Kind::kGroup) {
            page.text({kInset * c, text_top + 0.1F * c}, 0.8F * c, control_actions()[row.action].group,
                      kAmber, Weight::kStrong);
            continue;
        }
        const bool chosen = index == selected_.row;
        if (chosen) {
            page.fill_round({0.7F * c, top}, {width - 1.0F * c, top + (kRow - 0.1F) * c}, 0.35F * c, kField);
        }
        const TextColor& ink = chosen ? kText : kQuiet;
        if (row.kind != Kind::kAction) {
            page.text({kInset * c, text_top}, 0.9F * c,
                      row.kind == Kind::kBack ? "Back"
                      : chosen && sure_       ? "Press again to set everything back"
                                              : "Set everything back to how the game came",
                      ink, chosen ? Weight::kStrong : Weight::kRegular);
            continue;
        }
        page.text({kInset * c, text_top}, 0.9F * c, control_actions()[row.action].name, ink);
        const bool waiting = chosen && listening_;
        if (waiting) {
            page.fill_round({kColumns.front() * width + 0.2F * c, top + 0.15F * c},
                            {kColumns.back() * width - 0.2F * c, top + (kRow - 0.25F) * c}, 0.3F * c, kGo);
            page.text_centred({(kColumns.front() + kColumns.back()) / 2.0F * width, middle - 0.05F * c},
                              0.9F * c, "Press a key or button", kInk, Weight::kStrong);
            continue;
        }
        for (std::size_t i = 0; i < kControlColumns; ++i) {
            const float left = kColumns.at(i) * width + 0.2F * c;
            const float right = kColumns.at(i + 1) * width - 0.2F * c;
            const auto button = bindings.button(row.action, static_cast<ControlColumn>(i));
            const bool focused = chosen && i == selected_.column;
            if (button || focused) {
                page.fill_round({left, top + 0.15F * c}, {right, top + (kRow - 0.25F) * c}, 0.3F * c,
                                focused ? kFocus : kField);
            }
            if (button) {
                const std::string name = name_of(*button);
                const float fits = (right - left - 0.6F * c) /
                                   std::max(print_width_px(name, 0.85F * c, Weight::kStrong), 1.0F);
                page.text_centred({(left + right) / 2.0F, middle - 0.05F * c},
                                  0.85F * c * std::min(fits, 1.0F), name, kText, Weight::kStrong);
            }
        }
    }
    if (rows_shown() < rows_.size()) { // How far down the list is.
        const float height = static_cast<float>(rows_shown()) * kRow * c;
        const float all = static_cast<float>(rows_.size());
        const float from = kTop * c + height * static_cast<float>(first_) / all;
        const float to = from + height * static_cast<float>(rows_shown()) / all;
        page.fill_round({width - (kScrollBar + 0.35F) * c, from}, {width - 0.35F * c, to},
                        kScrollBar / 2.0F * c, kFocus);
    }
    page.text({kInset * c, static_cast<float>(size_px.y) - 2.1F * c}, 0.9F * c, status_,
              listening_ ? kText : kQuiet);
    return page;
}

} // namespace circuit::game

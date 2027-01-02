#pragma once

#include "engine/input/input_state.h"
#include "game/control_map.h"
#include "game/ui_panel.h"

#include <cstddef>
#include <glm/vec2.hpp>
#include <optional>
#include <string>
#include <vector>

namespace circuit::game {

/// The list of what the keys do. Choose a line, and the next key or button that is pressed does it from then
/// on. The launch screen and the menu in flight both have it.
class ControlsPage {
public:
    enum class Result { kNothing, kChanged, kBack };

    /// `with_back` adds a line that leads back, for a menu without other pages beside it.
    explicit ControlsPage(bool with_back);

    /// Once per frame, with the real buttons beside those of with_menu_buttons(). Changes `bindings`.
    Result update(const input::InputState& input, ControlBindings& bindings);
    /// The page at a place of the window, in pixels; clicks are looked for there from then on.
    UiPanel panel(glm::ivec2 left_top_px, glm::uvec2 size_px, float capital_px,
                  const ControlBindings& bindings);
    /// Whether it takes the next button, whatever that does elsewhere.
    bool listening() const { return listening_; }
    /// When the page is shown or left.
    void reset();

private:
    enum class Kind { kGroup, kAction, kDefaults, kBack };
    struct Row {
        Kind kind = Kind::kAction;
        std::size_t action = 0;
    };
    struct Place {
        std::size_t row = 0;
        std::size_t column = 0;
        bool operator==(const Place&) const = default;
    };

    std::optional<Place> place_at(glm::vec2 window_px) const;
    std::size_t rows_shown() const;
    void select(std::size_t row);
    void move(int direction);
    Result press(ControlBindings& bindings);
    Result listen(const input::InputState& input, ControlBindings& bindings);

    std::vector<Row> rows_;
    Place selected_{1, 0};
    std::size_t first_ = 0; ///< The topmost row on the screen.
    bool listening_ = false;
    bool sure_ = false; ///< The line that sets everything back was pressed once.
    std::string status_;
    glm::ivec2 left_top_px_{0};
    glm::uvec2 size_px_{1};
    float capital_px_ = 10.0F;
    glm::vec2 pointer_px_{-1.0F};
};

} // namespace circuit::game

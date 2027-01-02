#pragma once

#include "engine/core/key_value_file.h"
#include "engine/core/result.h"
#include "engine/input/input_state.h"

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::game {

/// Something that a key or button does during a flight. The rest of the game knows it by the Key that does it
/// until the player chooses another one.
struct ControlAction {
    std::string_view id;    ///< In the settings file.
    std::string_view name;  ///< On the screen.
    std::string_view group; ///< Those of a group stand together.
    input::Key key = input::Key::kCount;
};
/// "Keyboard" has the buttons of the mouse too.
enum class ControlColumn { kKeyboard, kGamepad, kJoystick, kCount };
inline constexpr std::size_t kControlActions = 57;
inline constexpr std::size_t kControlColumns = static_cast<std::size_t>(ControlColumn::kCount);

std::span<const ControlAction, kControlActions> control_actions();
ControlColumn column_of(input::Button::Device device);
/// Whether the player can choose it. Esc opens the menu, Delete empties a field, and the system has some.
bool can_assign(input::Button button);

/// Which button does what. Each does one thing, and each action has up to one button of each column.
class ControlBindings {
public:
    ControlBindings(); ///< As the game comes.

    std::optional<input::Button> button(std::size_t action, ControlColumn column) const;
    /// Gives a button to an action. Returns the action that had it before, if another one did.
    std::optional<std::size_t> assign(std::size_t action, input::Button button);
    void clear(std::size_t action, ControlColumn column);
    bool operator==(const ControlBindings&) const = default;

    /// Lines for the settings file: what differs from the defaults.
    std::string file_text() const;
    /// An unknown name, or one button for two actions, is an error.
    static core::Result<ControlBindings> from_file(const core::KeyValueFile& file);

    /// The button to name in a sentence: the key, or that of another device if there is no key.
    std::string name_for(std::size_t action) const;
    /// Writes the player's keys into a text that has the original ones in angle brackets: "Gear up with <G>".
    std::string spelled(std::string_view text) const;

private:
    std::array<std::array<std::optional<input::Button>, kControlColumns>, kControlActions> buttons_;
};

/// Turns buttons into the keys that the flight listens to.
class ControlMap {
public:
    /// The input of a frame with the keys as the player chose them. Esc and Shift are always themselves.
    input::InputState update(const input::InputState& frame, const ControlBindings& bindings);

private:
    void set(std::size_t action, bool down, std::chrono::nanoseconds time);

    ControlBindings bindings_;
    std::vector<input::Button> held_;
    input::InputState keys_;
};

/// The input of a frame for a menu, where a gamepad or the hat of a joystick does what arrows, Enter, Esc and
/// the square brackets do.
input::InputState with_menu_buttons(const input::InputState& frame);

} // namespace circuit::game

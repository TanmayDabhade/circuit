#include "game/control_map.h"

#include <algorithm>
#include <format>

namespace circuit::game {
namespace {

using input::Button;
using input::GamepadButton;
using input::HatDirection;
using input::Key;
using Device = Button::Device;

constexpr std::string_view kFlying = "Flying";
constexpr std::string_view kSystems = "Systems";
constexpr std::string_view kStores = "Stores";
constexpr std::string_view kViews = "Views";
constexpr std::string_view kHead = "Head and outside camera";
constexpr std::string_view kNavigation = "Navigation";
constexpr std::string_view kOthers = "With others";
constexpr std::string_view kGame = "Game";

constexpr std::array<ControlAction, kControlActions> kActions{{
    {"nose_up", "Nose up", kFlying, Key::kDown},
    {"nose_down", "Nose down", kFlying, Key::kUp},
    {"roll_left", "Roll left", kFlying, Key::kLeft},
    {"roll_right", "Roll right", kFlying, Key::kRight},
    {"rudder_left", "Rudder and nose wheel left", kFlying, Key::kZ},
    {"rudder_right", "Rudder and nose wheel right", kFlying, Key::kX},
    {"throttle_up", "More throttle", kFlying, Key::kEquals},
    {"throttle_down", "Less throttle", kFlying, Key::kMinus},
    {"gear", "Landing gear", kSystems, Key::kG},
    {"flaps_down", "Flaps down", kSystems, Key::kRightBracket},
    {"flaps_up", "Flaps up", kSystems, Key::kLeftBracket},
    {"brakes", "Brakes", kSystems, Key::kB},
    {"brake_left", "Left brake", kSystems, Key::kComma},
    {"brake_right", "Right brake", kSystems, Key::kPeriod},
    {"speed_brake", "Speed brake", kSystems, Key::kK},
    {"hook", "Arresting hook", kSystems, Key::kJ},
    {"visor", "Visor of the helmet", kSystems, Key::kV},
    {"bays", "Weapon bays", kStores, Key::kO},
    {"arm", "Master arm", kStores, Key::kU},
    {"next_store", "Next weapon", kStores, Key::kI},
    {"release", "Release", kStores, Key::kSpace},
    {"view_chase", "Behind the aircraft", kViews, Key::k8},
    {"view_cockpit", "Cockpit", kViews, Key::k9},
    {"view_fly_by", "Fly-by", kViews, Key::k0},
    {"view_quarter", "From ahead at the side", kViews, Key::k1},
    {"view_left", "From the left", kViews, Key::k2},
    {"view_right", "From the right", kViews, Key::k3},
    {"view_front", "From the front", kViews, Key::k4},
    {"view_rear", "From the rear", kViews, Key::k5},
    {"view_top", "From above", kViews, Key::k6},
    {"view_runway", "With the runway", kViews, Key::k7},
    {"look_ahead", "Look ahead, or back to the aircraft", kHead, Key::kR},
    {"lean_forward", "Forward", kHead, Key::kW},
    {"lean_back", "Back", kHead, Key::kS},
    {"lean_left", "Left", kHead, Key::kA},
    {"lean_right", "Right", kHead, Key::kD},
    {"lean_down", "Down", kHead, Key::kQ},
    {"lean_up", "Up", kHead, Key::kE},
    {"tower", "Call the tower", kNavigation, Key::kT},
    {"map", "Map", kNavigation, Key::kM},
    {"map_page", "Next page of the map", kNavigation, Key::kMapPage},
    {"radar_range", "Range of the round map", kNavigation, Key::kN},
    {"instruments", "Instruments in a window", kNavigation, Key::kH},
    {"talk", "Talk on the radio, while held", kOthers, Key::kC},
    {"channel", "Next channel of the radio", kOthers, Key::kL},
    {"write_all", "Write to all", kOthers, Key::kEnter},
    {"write_team", "Write to the team", kOthers, Key::kY},
    {"roster", "Who is there, while held", kOthers, Key::kTab},
    {"say_ready", "Say: ready", kOthers, Key::kF5},
    {"say_taking_off", "Say: taking off", kOthers, Key::kF6},
    {"say_final", "Say: on final", kOthers, Key::kF7},
    {"say_good_flight", "Say: good flight", kOthers, Key::kF8},
    {"menu", "Pause and menu", kGame, Key::kEscape},
    {"restart", "Start again", kGame, Key::kBackspace},
    {"fullscreen", "Fullscreen", kGame, Key::kF},
    {"frame_times", "Frame times", kGame, Key::kF3},
    {"picture", "Save a picture", kGame, Key::kF12},
}};

/// Where a key is on a keyboard of US layout, as the game comes.
struct Place {
    Key key;
    std::string_view name;
};
constexpr std::array<Place, 57> kPlaces{{
    {Key::kMapPage, "P"},
    {Key::kDown, "Down"},
    {Key::kUp, "Up"},
    {Key::kLeft, "Left"},
    {Key::kRight, "Right"},
    {Key::kZ, "Z"},
    {Key::kX, "X"},
    {Key::kEquals, "="},
    {Key::kMinus, "-"},
    {Key::kG, "G"},
    {Key::kRightBracket, "]"},
    {Key::kLeftBracket, "["},
    {Key::kB, "B"},
    {Key::kComma, ","},
    {Key::kPeriod, "."},
    {Key::kK, "K"},
    {Key::kJ, "J"},
    {Key::kV, "V"},
    {Key::kO, "O"},
    {Key::kU, "U"},
    {Key::kI, "I"},
    {Key::kSpace, "Space"},
    {Key::k8, "8"},
    {Key::k9, "9"},
    {Key::k0, "0"},
    {Key::k1, "1"},
    {Key::k2, "2"},
    {Key::k3, "3"},
    {Key::k4, "4"},
    {Key::k5, "5"},
    {Key::k6, "6"},
    {Key::k7, "7"},
    {Key::kR, "R"},
    {Key::kW, "W"},
    {Key::kS, "S"},
    {Key::kA, "A"},
    {Key::kD, "D"},
    {Key::kQ, "Q"},
    {Key::kE, "E"},
    {Key::kT, "T"},
    {Key::kM, "M"},
    {Key::kN, "N"},
    {Key::kH, "H"},
    {Key::kC, "C"},
    {Key::kL, "L"},
    {Key::kEnter, "Enter"},
    {Key::kY, "Y"},
    {Key::kTab, "Tab"},
    {Key::kF5, "F5"},
    {Key::kF6, "F6"},
    {Key::kF7, "F7"},
    {Key::kF8, "F8"},
    {Key::kEscape, "Esc"},
    {Key::kBackspace, "Backspace"},
    {Key::kF, "F"},
    {Key::kF3, "F3"},
    {Key::kF12, "F12"},
}};

struct Default {
    Key key = Key::kCount;
    Button button;
};
constexpr std::array<Default, 21> kOtherDefaults{{
    {Key::kG, input::gamepad_button(GamepadButton::kY)},
    {Key::kB, input::gamepad_button(GamepadButton::kA)},
    {Key::k8, input::gamepad_button(GamepadButton::kX)},
    {Key::k9, input::gamepad_button(GamepadButton::kB)},
    {Key::k0, input::gamepad_button(GamepadButton::kRightStick)},
    {Key::kH, input::gamepad_button(GamepadButton::kLeftStick)},
    {Key::kComma, input::gamepad_button(GamepadButton::kLeftShoulder)},
    {Key::kPeriod, input::gamepad_button(GamepadButton::kRightShoulder)},
    {Key::kLeftBracket, input::gamepad_button(GamepadButton::kUp)},
    {Key::kRightBracket, input::gamepad_button(GamepadButton::kDown)},
    {Key::kU, input::gamepad_button(GamepadButton::kLeft)},
    {Key::kI, input::gamepad_button(GamepadButton::kRight)},
    {Key::kSpace, input::gamepad_button(GamepadButton::kBack)},
    {Key::kEscape, input::gamepad_button(GamepadButton::kStart)},
    {Key::kB, {Device::kJoystick, 0}},
    {Key::kG, {Device::kJoystick, 1}},
    {Key::kLeftBracket, {Device::kJoystick, 2}},
    {Key::kRightBracket, {Device::kJoystick, 3}},
    {Key::kU, {Device::kJoystick, 4}},
    {Key::kI, {Device::kJoystick, 5}},
    {Key::kSpace, {Device::kJoystick, 6}},
}};

std::optional<std::size_t> action_of(Key key) {
    const auto found = std::ranges::find(kActions, key, &ControlAction::key);
    return found == kActions.end() ? std::nullopt
                                   : std::optional(static_cast<std::size_t>(found - kActions.begin()));
}

constexpr std::array<std::string_view, kControlColumns> kColumnIds{"key", "gamepad", "joystick"};
constexpr std::string_view kMousePrefix = "Mouse ";

std::string file_key(std::size_t action, std::size_t column) {
    return std::format("control.{}.{}", kActions.at(action).id, kColumnIds.at(column));
}

/// From the name in the settings file, where a button of the mouse stands among the keys.
std::optional<Button> parsed(std::size_t column, std::string_view name) {
    switch (static_cast<ControlColumn>(column)) {
    case ControlColumn::kGamepad:
        return button_from_name(Device::kGamepad, name);
    case ControlColumn::kJoystick:
        return button_from_name(Device::kJoystick, name);
    case ControlColumn::kKeyboard:
    case ControlColumn::kCount:
        break;
    }
    return button_from_name(name.starts_with(kMousePrefix) ? Device::kMouse : Device::kKeyboard, name);
}

} // namespace

std::span<const ControlAction, kControlActions> control_actions() {
    return kActions;
}

ControlColumn column_of(Device device) {
    return device == Device::kGamepad    ? ControlColumn::kGamepad
           : device == Device::kJoystick ? ControlColumn::kJoystick
                                         : ControlColumn::kKeyboard;
}

bool can_assign(Button button) {
    if (button.device == Device::kMouse) {
        return button.code != 1; // The left one points.
    }
    constexpr std::array<std::string_view, 5> kTaken{"Esc", "Delete", "Caps lock", "Left Cmd", "Key 231"};
    return button.device != Device::kKeyboard || std::ranges::find(kTaken, name_of(button)) == kTaken.end();
}

ControlBindings::ControlBindings() {
    for (const Place& place : kPlaces) {
        if (const auto action = action_of(place.key)) {
            buttons_.at(*action).front() = button_from_name(Device::kKeyboard, place.name);
        }
    }
    for (const Default& each : kOtherDefaults) {
        if (const auto action = action_of(each.key)) {
            assign(*action, each.button);
        }
    }
}

std::optional<Button> ControlBindings::button(std::size_t action, ControlColumn column) const {
    return buttons_.at(action).at(static_cast<std::size_t>(column));
}

std::optional<std::size_t> ControlBindings::assign(std::size_t action, Button button) {
    const auto column = static_cast<std::size_t>(column_of(button.device));
    std::optional<std::size_t> before;
    for (std::size_t i = 0; i < buttons_.size(); ++i) {
        if (i != action && buttons_.at(i).at(column) == button) {
            buttons_.at(i).at(column).reset();
            before = i;
        }
    }
    buttons_.at(action).at(column) = button;
    return before;
}

void ControlBindings::clear(std::size_t action, ControlColumn column) {
    buttons_.at(action).at(static_cast<std::size_t>(column)).reset();
}

std::string ControlBindings::file_text() const {
    const ControlBindings defaults;
    std::string text;
    for (std::size_t action = 0; action < kControlActions; ++action) {
        for (std::size_t column = 0; column < kControlColumns; ++column) {
            const auto& button = buttons_.at(action).at(column);
            if (button != defaults.buttons_.at(action).at(column)) {
                text +=
                    std::format("{} = {}\n", file_key(action, column), button ? name_of(*button) : "none");
            }
        }
    }
    return text;
}

core::Result<ControlBindings> ControlBindings::from_file(const core::KeyValueFile& file) {
    ControlBindings bindings;
    for (std::size_t action = 0; action < kControlActions; ++action) {
        for (std::size_t column = 0; column < kControlColumns; ++column) {
            const std::string key = file_key(action, column);
            if (!file.contains(key)) {
                continue;
            }
            const auto name = file.text(key);
            if (!name) {
                return name.error();
            }
            const auto button = parsed(column, name.value());
            if (name.value() != "none" && (!button || !can_assign(*button))) {
                return file.problem(key, std::format("cannot be '{}'", name.value()));
            }
            bindings.buttons_.at(action).at(column) = button;
        }
    }
    for (std::size_t column = 0; column < kControlColumns; ++column) {
        for (std::size_t action = 0; action < kControlActions; ++action) {
            for (std::size_t other = 0; other < action; ++other) {
                const auto& button = bindings.buttons_.at(action).at(column);
                if (button && button == bindings.buttons_.at(other).at(column)) {
                    return file.problem(file_key(action, column),
                                        std::format("is the same button as '{}'", file_key(other, column)));
                }
            }
        }
    }
    return bindings;
}

std::string ControlBindings::name_for(std::size_t action) const {
    for (const auto& button : buttons_.at(action)) {
        if (button) {
            return name_of(*button);
        }
    }
    return "(no key)";
}

std::string ControlBindings::spelled(std::string_view text) const {
    std::string result;
    while (!text.empty()) {
        const auto open = text.find('<');
        const auto close = text.find('>', open == std::string_view::npos ? text.size() : open);
        if (close == std::string_view::npos) {
            break;
        }
        const std::string_view name = text.substr(open + 1, close - open - 1);
        const auto place = std::ranges::find(kPlaces, name, &Place::name);
        const auto action = place == kPlaces.end() ? std::nullopt : action_of(place->key);
        result += text.substr(0, open);
        result += action ? name_for(*action) : std::string(name);
        text.remove_prefix(close + 1);
    }
    return result.append(text);
}

void ControlMap::set(std::size_t action, bool down, std::chrono::nanoseconds time) {
    keys_.set_key(kActions.at(action).key, down, time);
}

input::InputState ControlMap::update(const input::InputState& frame, const ControlBindings& bindings) {
    keys_.begin_frame();
    if (!(bindings == bindings_)) {
        bindings_ = bindings;
        // What was held does something else now, and only when it is pressed again.
        held_.clear();
        keys_.release_all();
    }
    const auto does = [&](std::size_t action, Button button) {
        return bindings_.button(action, column_of(button.device)) == button;
    };
    for (const input::ButtonChange& change : frame.button_changes()) {
        if (change.down) {
            held_.push_back(change.button);
        } else {
            std::erase(held_, change.button);
        }
        for (std::size_t action = 0; action < kControlActions; ++action) {
            if (does(action, change.button)) {
                // Another device may still hold it.
                set(action, std::ranges::any_of(held_, [&](Button each) { return does(action, each); }),
                    change.time);
            }
        }
    }
    for (const input::KeyChange& change : frame.key_changes()) {
        if (change.key == Key::kShift || change.key == Key::kEscape) {
            keys_.set_key(change.key, change.down, change.time);
        }
    }
    return frame.with_keys_of(keys_);
}

input::InputState with_menu_buttons(const input::InputState& frame) {
    struct Meaning {
        Button button;
        Key key;
    };
    static constexpr std::array<Meaning, 16> kMeanings{{
        {input::gamepad_button(GamepadButton::kUp), Key::kUp},
        {input::gamepad_button(GamepadButton::kDown), Key::kDown},
        {input::gamepad_button(GamepadButton::kLeft), Key::kLeft},
        {input::gamepad_button(GamepadButton::kRight), Key::kRight},
        {input::gamepad_button(GamepadButton::kA), Key::kEnter},
        {input::gamepad_button(GamepadButton::kB), Key::kEscape},
        {input::gamepad_button(GamepadButton::kStart), Key::kEscape},
        {input::gamepad_button(GamepadButton::kLeftShoulder), Key::kLeftBracket},
        {input::gamepad_button(GamepadButton::kRightShoulder), Key::kRightBracket},
        {input::hat_button(0, HatDirection::kUp), Key::kUp},
        {input::hat_button(0, HatDirection::kDown), Key::kDown},
        {input::hat_button(0, HatDirection::kLeft), Key::kLeft},
        {input::hat_button(0, HatDirection::kRight), Key::kRight},
        {{Device::kJoystick, 0}, Key::kEnter},
        {{Device::kJoystick, 1}, Key::kEscape},
        {{Device::kJoystick, 2}, Key::kRightBracket},
    }};
    input::InputState result = frame;
    for (const input::ButtonChange& change : frame.button_changes()) {
        const auto found = std::ranges::find(kMeanings, change.button, &Meaning::button);
        if (found != kMeanings.end() && change.down) { // Menus listen only to the moment of pressing.
            result.set_key(found->key, true, change.time);
        }
    }
    return result;
}

} // namespace circuit::game

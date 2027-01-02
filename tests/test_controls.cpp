// Choosing what the keys and buttons do.
#include "engine/core/key_value_file.h"
#include "game/control_map.h"
#include "game/controls_page.h"
#include "game/flight_controls.h"
#include "game/key_list.h"
#include "game/menu.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <optional>
#include <set>
#include <string>
#include <string_view>

using namespace circuit;
using game::ControlBindings;
using game::ControlColumn;
using input::Button;
using input::Key;
using Device = Button::Device;

namespace {

Button key(std::string_view name) {
    const auto button = input::button_from_name(Device::kKeyboard, name);
    REQUIRE(button);
    return *button;
}

std::size_t action(std::string_view id) {
    const auto actions = game::control_actions();
    const auto found = std::ranges::find(actions, id, &game::ControlAction::id);
    REQUIRE(found != actions.end());
    return static_cast<std::size_t>(found - actions.begin());
}

core::Result<ControlBindings> reread(std::string_view text) {
    return ControlBindings::from_file(core::KeyValueFile::parse(text, "settings.cfg").value());
}

/// The page in a window, with somebody who presses things.
struct Desk {
    static constexpr glm::uvec2 kSize{1000, 400};
    game::ControlsPage page{false};
    ControlBindings bindings;
    input::InputState input;
    game::UiPanel shown = page.panel({0, 0}, kSize, 10.0F, bindings);

    game::ControlsPage::Result frame() {
        const auto result = page.update(game::with_menu_buttons(input), bindings);
        shown = page.panel({0, 0}, kSize, 10.0F, bindings);
        input.begin_frame();
        return result;
    }
    game::ControlsPage::Result press(Key menu_key, std::string_view name) {
        if (menu_key != Key::kCount) { // Most keys mean nothing to the menus.
            input.set_key(menu_key, true);
        }
        return press(key(name), menu_key);
    }
    game::ControlsPage::Result press(Button button, Key menu_key = Key::kCount) {
        input.set_button(button, true);
        const auto result = frame();
        input.set_button(button, false);
        if (menu_key != Key::kCount) {
            input.set_key(menu_key, false);
        }
        frame();
        return result;
    }
    bool shows(std::string_view text) const {
        return std::ranges::any_of(shown.elements, [&](const auto& each) { return each.text == text; });
    }
    /// Where a text stands.
    glm::vec2 place(std::string_view text) const {
        const auto found = std::ranges::find(shown.elements, text, &game::UiPanel::Element::text);
        REQUIRE(found != shown.elements.end());
        return found->from + glm::vec2(2.0F);
    }
};

} // namespace

TEST_CASE("Every button has a name that leads back to it", "[controls]") {
    for (const Device device : {Device::kKeyboard, Device::kMouse, Device::kGamepad, Device::kJoystick}) {
        std::set<std::string> names;
        for (std::uint16_t code = 0; code < 300; ++code) {
            const Button button{device, code};
            const std::string name = name_of(button);
            CAPTURE(name);
            CHECK(names.insert(name).second);
            CHECK(input::button_from_name(device, name) == button);
        }
    }
    const Button hat = input::hat_button(1, input::HatDirection::kLeft);
    CHECK(name_of(hat) == "Hat 2 left");
    CHECK(input::button_from_name(Device::kJoystick, "Hat 2 left") == hat);
    // HID Usage Tables 1.5, page 7: 04 is A, 27h is 0, E4h is the right control key.
    CHECK(key("A").code == 0x04);
    CHECK(key("0").code == 0x27);
    CHECK(key("Right Ctrl").code == 0xE4);
    CHECK_FALSE(input::button_from_name(Device::kKeyboard, "Any"));
    CHECK_FALSE(input::button_from_name(Device::kJoystick, "Button 0"));
}

TEST_CASE("As the game comes, every action has a key, and no button does two things", "[controls]") {
    const ControlBindings bindings;
    std::set<std::string> ids;
    std::set<Key> keys;
    for (std::size_t i = 0; i < game::kControlActions; ++i) {
        CAPTURE(game::control_actions()[i].id);
        CHECK(bindings.button(i, ControlColumn::kKeyboard));
        CHECK(ids.insert(std::string(game::control_actions()[i].id)).second);
        CHECK(keys.insert(game::control_actions()[i].key).second);
    }
    CHECK(reread("x = 1").value() == bindings);
    CHECK(bindings.file_text().empty());
    CHECK(bindings.button(action("gear"), ControlColumn::kGamepad) ==
          input::gamepad_button(input::GamepadButton::kY));
    CHECK(bindings.button(action("brakes"), ControlColumn::kJoystick) == Button{Device::kJoystick, 0});
}

TEST_CASE("The chosen button does it, and the old one no longer", "[controls]") {
    ControlBindings bindings;
    game::ControlMap map;
    input::InputState devices;
    const auto frame = [&] {
        const input::InputState result = map.update(devices, bindings);
        devices.begin_frame();
        return result;
    };
    bindings.assign(action("gear"), key("F9"));
    CHECK(bindings.assign(action("brakes"), key("G")) == std::nullopt);
    frame();

    devices.set_button(key("F9"), true, std::chrono::nanoseconds(7));
    input::InputState now = frame();
    CHECK(now.pressed(Key::kG));
    REQUIRE(now.key_changes().size() == 1);
    CHECK(now.key_changes().front().time == std::chrono::nanoseconds(7)); // For the step it belongs to.
    game::FlightControls controls(1);
    CHECK_FALSE(controls.step(now).gear_down);
    devices.set_button(key("F9"), false);
    devices.set_button(key("G"), true);
    now = frame();
    CHECK_FALSE(now.down(Key::kG));
    CHECK(now.down(Key::kB));

    // Two devices hold the brakes; letting go of one is not enough.
    devices.set_button({Device::kJoystick, 0}, true);
    frame();
    devices.set_button(key("G"), false);
    CHECK(frame().down(Key::kB));
    devices.set_button({Device::kJoystick, 0}, false);
    CHECK_FALSE(frame().down(Key::kB));

    // A change while something is held lets go of it, and its release does no harm.
    devices.set_button(key("G"), true);
    CHECK(frame().down(Key::kB));
    bindings.assign(action("hook"), key("G"));
    now = frame();
    CHECK_FALSE(now.down(Key::kB));
    CHECK_FALSE(now.down(Key::kJ));
    devices.set_button(key("G"), false);
    CHECK(frame().key_changes().empty());

    // Esc always opens the menu. Losing the window lets go of everything.
    devices.set_key(Key::kEscape, true);
    devices.set_button(key("F9"), true);
    CHECK(frame().pressed(Key::kEscape));
    devices.release_all();
    now = frame();
    CHECK_FALSE(now.down(Key::kG));
    CHECK_FALSE(now.down(Key::kEscape));
}

TEST_CASE("The settings file keeps the chosen buttons", "[controls]") {
    ControlBindings bindings;
    CHECK(bindings.assign(action("gear"), key("B")) == action("brakes"));
    bindings.assign(action("talk"), {Device::kMouse, 4});
    bindings.assign(action("talk"), {Device::kJoystick, 11});
    bindings.assign(action("throttle_up"), key("Num +"));
    bindings.assign(action("map"), key("="));
    bindings.clear(action("view_top"), ControlColumn::kKeyboard);
    const std::string text = bindings.file_text();
    CHECK(text.find("control.gear.key = B\n") != std::string::npos);
    CHECK(text.find("control.brakes.key = none\n") != std::string::npos);
    CHECK(text.find("control.talk.key = Mouse 4\n") != std::string::npos);
    CHECK(text.find("control.talk.joystick = Button 12\n") != std::string::npos);
    const auto again = reread(text);
    REQUIRE(again);
    CHECK(again.value() == bindings);

    CHECK_FALSE(reread("control.gear.key = Gee"));
    CHECK_FALSE(reread("control.gear.key = Delete"));
    const auto twice = reread("control.gear.key = B");
    REQUIRE_FALSE(twice);
    CHECK_THAT(twice.error().message, Catch::Matchers::ContainsSubstring("control.brakes.key"));
}

TEST_CASE("Hints name the keys that the player chose", "[controls]") {
    ControlBindings bindings;
    CHECK(bindings.spelled("Raise the gear with <G>, hold <=>, brake with <B>") ==
          "Raise the gear with G, hold =, brake with B");
    CHECK(bindings.spelled("<<> 5 < 6") == "< 5 < 6");
    bindings.assign(action("gear"), key("F9"));
    bindings.clear(action("brakes"), ControlColumn::kKeyboard);
    CHECK(bindings.spelled("<G> and <B>") == "F9 and A"); // The gamepad still has it.
    bindings.clear(action("brakes"), ControlColumn::kGamepad);
    bindings.clear(action("brakes"), ControlColumn::kJoystick);
    CHECK(bindings.spelled("<B>") == "(no key)");
    const auto list = game::key_list(bindings);
    CHECK(std::ranges::any_of(list, [](const auto& line) { return line.first == "F9"; }));
    CHECK(std::ranges::none_of(list, [](const auto& line) {
        return line.first.find('<') != std::string::npos || line.second.find('<') != std::string::npos;
    }));
}

TEST_CASE("The page listens for the next button and gives it to the action", "[controls]") {
    Desk desk;
    desk.frame();
    CHECK(desk.shows("Nose up"));
    // The press that begins it is not the answer.
    CHECK(desk.press(Key::kEnter, "Enter") == game::ControlsPage::Result::kNothing);
    CHECK(desk.page.listening());
    CHECK(desk.shows("Press a key or button"));
    // What moves through the menu elsewhere is a key like others now.
    CHECK(desk.press(Key::kLeft, "Left") == game::ControlsPage::Result::kChanged);
    CHECK_FALSE(desk.page.listening());
    CHECK(desk.bindings.button(action("nose_up"), ControlColumn::kKeyboard) == key("Left"));
    CHECK_FALSE(desk.bindings.button(action("roll_left"), ControlColumn::kKeyboard));
    CHECK(desk.shows("Left now does this, and no longer: Roll left"));

    // A button of a gamepad goes to its own column, whichever is chosen.
    desk.press(Key::kDown, "Down");
    desk.press(Key::kEnter, "Enter");
    desk.press(input::gamepad_button(input::GamepadButton::kB));
    CHECK(desk.bindings.button(action("nose_down"), ControlColumn::kGamepad) ==
          input::gamepad_button(input::GamepadButton::kB));
    CHECK(desk.bindings.button(action("nose_down"), ControlColumn::kKeyboard) == key("Up"));

    // Esc leaves it, Delete takes it away, some cannot be had.
    desk.press(Key::kEnter, "Enter");
    const ControlBindings before = desk.bindings;
    CHECK(desk.press(Key::kCount, "Caps lock") == game::ControlsPage::Result::kNothing);
    CHECK(desk.page.listening());
    CHECK(desk.press(Key::kEscape, "Esc") == game::ControlsPage::Result::kNothing);
    CHECK_FALSE(desk.page.listening());
    CHECK(desk.bindings == before);
    desk.press(Key::kEnter, "Enter");
    desk.press(key("Delete"));
    CHECK_FALSE(desk.bindings.button(action("nose_down"), ControlColumn::kGamepad));

    // The last line sets everything back, when it is pressed twice.
    desk.press(Key::kUp, "Up");
    desk.press(Key::kUp, "Up");
    CHECK(desk.shows("Set everything back to how the game came"));
    desk.press(Key::kEnter, "Enter");
    CHECK_FALSE(desk.bindings == ControlBindings{});
    desk.press(Key::kEnter, "Enter");
    CHECK(desk.bindings == ControlBindings{});
}

TEST_CASE("The page can be used with a mouse", "[controls]") {
    Desk desk;
    desk.frame();
    desk.input.set_pointer(desk.place("Roll right"));
    desk.input.set_orbit_button(true);
    desk.frame();
    CHECK(desk.page.listening());
    desk.input.set_orbit_button(false);
    desk.press({Device::kMouse, 5});
    CHECK(desk.bindings.button(action("roll_right"), ControlColumn::kKeyboard) == Button{Device::kMouse, 5});
    CHECK(desk.shows("Mouse 5"));
    // The wheel brings the end of the list, and no farther.
    CHECK_FALSE(desk.shows("Save a picture"));
    desk.input.add_wheel(-100.0F);
    desk.frame();
    CHECK(desk.shows("Save a picture"));
    CHECK_FALSE(desk.shows("Nose up"));
    desk.input.add_wheel(100.0F);
    desk.frame();
    CHECK(desk.shows("Nose up"));
}

TEST_CASE("The menu in flight has the same page, and a gamepad can use both", "[controls][menu]") {
    constexpr glm::uvec2 kWindow{1280, 800};
    game::Menu menu{game::Settings{}};
    menu.open_pause(true);
    input::InputState input;
    const auto tap = [&](input::GamepadButton button) {
        input.begin_frame();
        input.set_button(input::gamepad_button(button), true);
        const auto action_taken = menu.update(game::with_menu_buttons(input), kWindow);
        input.begin_frame();
        input.set_button(input::gamepad_button(button), false);
        menu.update(game::with_menu_buttons(input), kWindow);
        return action_taken;
    };
    tap(input::GamepadButton::kUp);
    tap(input::GamepadButton::kUp); // From "Continue" over "Quit" to "Controls".
    tap(input::GamepadButton::kA);
    CHECK_FALSE(menu.listening());
    const core::Image page = menu.image(kWindow);
    CHECK_FALSE(menu.changed());
    input.begin_frame();
    menu.update(input, kWindow);
    CHECK_FALSE(menu.changed()); // Nothing happened, so nothing is painted.
    tap(input::GamepadButton::kA);
    CHECK(menu.listening());
    CHECK(menu.changed());
    tap(input::GamepadButton::kX);
    CHECK_FALSE(menu.listening());
    CHECK(menu.settings().controls.button(action("nose_up"), ControlColumn::kGamepad) ==
          input::gamepad_button(input::GamepadButton::kX));
    CHECK(menu.image(kWindow).rgba != page.rgba);
    CHECK(tap(input::GamepadButton::kB) == std::nullopt);                // Back to the first page,
    CHECK(tap(input::GamepadButton::kB) == game::Menu::Action::kResume); // and to the flight.
}

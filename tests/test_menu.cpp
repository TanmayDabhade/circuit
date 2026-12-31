#include "engine/input/input_state.h"
#include "game/menu.h"

#include <catch_amalgamated.hpp>
#include <optional>
#include <set>

using namespace circuit;
using game::Menu;
using input::Key;
using Action = Menu::Action;

namespace {

constexpr glm::uvec2 kWindow{1280, 800};

/// A player with a keyboard and a mouse, one event per frame.
struct Player {
    explicit Player(Menu& used) : menu(used) {}

    std::optional<Action> press(Key key) {
        input.begin_frame();
        input.set_key(key, true);
        const auto action = menu.update(input, kWindow);
        input.begin_frame();
        input.set_key(key, false);
        CHECK_FALSE(menu.update(input, kWindow));
        return action;
    }
    std::optional<Action> move_to(glm::vec2 position_px) {
        input.begin_frame();
        input.set_pointer(position_px);
        return menu.update(input, kWindow);
    }
    std::optional<Action> click(glm::vec2 position_px) {
        CHECK_FALSE(move_to(position_px));
        input.begin_frame();
        input.set_orbit_button(true);
        const auto action = menu.update(input, kWindow);
        input.begin_frame();
        input.set_orbit_button(false);
        CHECK_FALSE(menu.update(input, kWindow));
        return action;
    }

    Menu& menu;
    input::InputState input;
};

Menu opened(bool may_restart = true) {
    Menu menu{game::Settings{}};
    menu.open_pause(may_restart);
    return menu;
}

/// Everything one click can do anywhere in the window.
std::set<Action> clicked_everywhere() {
    std::set<Action> actions;
    for (float y = 0.0F; y < static_cast<float>(kWindow.y); y += 8.0F) {
        Menu menu = opened();
        Player player(menu);
        if (const auto action = player.click({kWindow.x / 2.0F, y})) {
            actions.insert(*action);
        }
    }
    return actions;
}

} // namespace

TEST_CASE("The mouse reaches every action", "[menu]") {
    CHECK(clicked_everywhere() == std::set{Action::kResume, Action::kRestart, Action::kLeaveFlight,
                                           Action::kVolume, Action::kFullscreen, Action::kQuit});
}

TEST_CASE("A click beside the menu does nothing", "[menu]") {
    Menu menu = opened();
    Player player(menu);
    for (const glm::vec2 place :
         {glm::vec2(5.0F, 400.0F), glm::vec2(1275.0F, 400.0F), glm::vec2(640.0F, 3.0F)}) {
        CHECK_FALSE(player.click(place));
    }
    CHECK(menu.is_open());
}

TEST_CASE("Escape goes back one step", "[menu]") {
    Menu paused = opened();
    Player player(paused);
    for (int i = 0; i < 5; ++i) {
        player.press(Key::kDown);
    }
    CHECK_FALSE(player.press(Key::kEnter)); // The page with the keys.
    CHECK_FALSE(player.press(Key::kEscape));
    CHECK(player.press(Key::kEscape) == Action::kResume);
}

TEST_CASE("A recorded flight can only be continued", "[menu]") {
    Menu menu = opened(false);
    Player player(menu);
    std::set<Action> actions;
    for (int i = 0; i < 5; ++i) {
        if (const auto action = player.press(Key::kEnter)) {
            actions.insert(*action);
        } else {
            player.press(Key::kEscape); // Leave the keys.
        }
        player.press(Key::kDown);
    }
    CHECK(actions == std::set{Action::kResume, Action::kVolume, Action::kFullscreen, Action::kQuit});
}

TEST_CASE("Nothing can be chosen while a flight loads", "[menu]") {
    Menu menu = opened();
    menu.image(kWindow);
    menu.open_loading("Halden Air Base", {"F-16C", "Loading the ground ..."});
    CHECK(menu.is_open());
    CHECK(menu.changed());
    CHECK(menu.image(kWindow).width > 0);
    Player player(menu);
    for (const Key key : {Key::kEnter, Key::kEscape, Key::kDown, Key::kRight}) {
        CHECK_FALSE(player.press(key));
    }
    CHECK_FALSE(player.click({kWindow.x / 2.0F, kWindow.y / 2.0F}));
}

TEST_CASE("The menu fits every window and is painted only when it changes", "[menu]") {
    for (const glm::uvec2 window :
         {glm::uvec2(320, 240), glm::uvec2(1280, 800), glm::uvec2(800, 2000), glm::uvec2(3840, 2160)}) {
        CAPTURE(window.x, window.y);
        const auto check = [&window](Menu& menu) {
            CHECK(menu.changed());
            const core::Image image = menu.image(window);
            CHECK_FALSE(menu.changed());
            CHECK((image.width <= window.x && image.height <= window.y));
            CHECK((menu.left_top_px(window).x >= 0 && menu.left_top_px(window).y >= 0));
        };
        Menu menu = opened();
        Player player(menu);
        check(menu);
        for (int i = 0; i < 5; ++i) {
            player.press(Key::kDown);
        }
        player.press(Key::kEnter); // The keys.
        check(menu);
        menu.open_loading("Halden Air Base", {"F-16C", "Loading the ground ..."});
        check(menu);
    }
    Menu menu = opened();
    menu.image(kWindow);
    Player player(menu);
    CHECK_FALSE(player.move_to({1.0F, 1.0F}));
    CHECK_FALSE(menu.changed());
    player.press(Key::kDown);
    CHECK(menu.changed());
}

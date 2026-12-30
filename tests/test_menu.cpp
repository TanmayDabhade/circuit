#include "engine/input/input_state.h"
#include "game/menu.h"

#include <catch_amalgamated.hpp>
#include <chrono>
#include <optional>
#include <set>
#include <string>
#include <vector>

using namespace circuit;
using game::Menu;
using game::StartPlace;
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

Menu opened(bool in_flight = false, bool may_restart = true) {
    Menu menu(game::Settings{}, StartPlace::kRunway, game::kDefaultLocalTime);
    menu.open(in_flight, may_restart);
    return menu;
}

/// Everything clicks can do anywhere in the window: each action, and whether a click changed a choice.
std::set<Action> clicked_everywhere(bool in_flight) {
    std::set<Action> actions;
    for (float y = 0.0F; y < static_cast<float>(kWindow.y); y += 8.0F) {
        Menu menu = opened(in_flight);
        Player player(menu);
        if (const auto action = player.click({kWindow.x / 2.0F, y})) {
            actions.insert(*action);
        }
    }
    return actions;
}

} // namespace

TEST_CASE("Enter alone starts the first flight", "[menu]") {
    Menu menu = opened();
    Player player(menu);
    CHECK(player.press(Key::kEnter) == Action::kNewFlight);
    CHECK(menu.start() == StartPlace::kRunway);
    CHECK(menu.local_time() == game::kDefaultLocalTime);
}

TEST_CASE("The keyboard reaches every choice", "[menu]") {
    Menu menu = opened();
    Player player(menu);
    CHECK_FALSE(player.press(Key::kDown));
    CHECK_FALSE(player.press(Key::kRight));
    CHECK(menu.start() == StartPlace::kStand);
    CHECK_FALSE(player.press(Key::kLeft));
    CHECK_FALSE(player.press(Key::kLeft));
    CHECK(menu.start() == StartPlace::kAir); // Round the end of the list.

    CHECK_FALSE(player.press(Key::kDown));
    std::set<std::chrono::minutes> times;
    for (int i = 0; i < 6; ++i) {
        CHECK_FALSE(player.press(Key::kRight));
        times.insert(menu.local_time());
    }
    CHECK(times.size() == 6);
    CHECK(menu.local_time() == game::kDefaultLocalTime);

    CHECK_FALSE(player.press(Key::kDown)); // Keys.
    CHECK_FALSE(player.press(Key::kDown));
    CHECK(player.press(Key::kRight) == Action::kVolume);
    CHECK(menu.settings().volume == Catch::Approx(0.8));
    CHECK_FALSE(player.press(Key::kDown));
    CHECK_FALSE(player.press(Key::kRight));
    CHECK(menu.settings().quality == rendering::GraphicsQuality::kHigh);
    CHECK_FALSE(player.press(Key::kDown));
    CHECK(player.press(Key::kEnter) == Action::kFullscreen);
    CHECK(menu.settings().fullscreen);
    CHECK_FALSE(player.press(Key::kDown));
    CHECK(player.press(Key::kEnter) == Action::kQuit);
    CHECK_FALSE(player.press(Key::kDown)); // From the last line to the first.
    CHECK(player.press(Key::kSpace) == Action::kNewFlight);
}

TEST_CASE("The mouse reaches every action", "[menu]") {
    CHECK(clicked_everywhere(false) ==
          std::set{Action::kNewFlight, Action::kVolume, Action::kFullscreen, Action::kQuit});
    CHECK(clicked_everywhere(true) ==
          std::set{Action::kNewFlight, Action::kResume, Action::kVolume, Action::kFullscreen, Action::kQuit});
}

TEST_CASE("A click beside the menu does nothing", "[menu]") {
    Menu menu = opened();
    Player player(menu);
    for (const glm::vec2 place :
         {glm::vec2(5.0F, 400.0F), glm::vec2(1275.0F, 400.0F), glm::vec2(640.0F, 3.0F)}) {
        CHECK_FALSE(player.click(place));
    }
    CHECK(menu.start() == StartPlace::kRunway);
}

TEST_CASE("A time from the command line stays until it is changed", "[menu]") {
    for (const auto& [key, expected] :
         {std::pair{Key::kRight, 18 * 60 + 30}, std::pair{Key::kLeft, 17 * 60 + 45}}) {
        Menu menu(game::Settings{}, StartPlace::kStand, std::chrono::minutes(18 * 60 + 7));
        menu.open(false, true);
        Player player(menu);
        player.press(Key::kDown);
        player.press(Key::kDown);
        CHECK(menu.local_time().count() == 18 * 60 + 7);
        player.press(key);
        CHECK(menu.local_time().count() == expected);
    }
}

TEST_CASE("Escape goes back one step", "[menu]") {
    Menu paused = opened(true);
    Player player(paused);
    for (int i = 0; i < 4; ++i) {
        player.press(Key::kDown);
    }
    CHECK_FALSE(player.press(Key::kEnter)); // The page with the keys.
    CHECK_FALSE(player.press(Key::kEscape));
    CHECK(player.press(Key::kEscape) == Action::kResume);

    Menu first = opened(false);
    CHECK_FALSE(Player(first).press(Key::kEscape)); // There is nothing to go back to.
}

TEST_CASE("A recorded flight can only be continued", "[menu]") {
    Menu menu = opened(true, false);
    Player player(menu);
    std::vector<Action> actions;
    for (int i = 0; i < 6; ++i) {
        if (const auto action = player.press(Key::kEnter)) {
            actions.push_back(*action);
        } else {
            player.press(Key::kEscape); // Leave the keys.
        }
        player.press(Key::kDown);
    }
    CHECK(actions.front() == Action::kResume);
    CHECK(std::ranges::find(actions, Action::kNewFlight) == actions.end());
}

TEST_CASE("The menu fits every window and is painted only when it changes", "[menu]") {
    for (const glm::uvec2 window :
         {glm::uvec2(320, 240), glm::uvec2(1280, 800), glm::uvec2(800, 2000), glm::uvec2(3840, 2160)}) {
        CAPTURE(window.x, window.y);
        for (const bool keys : {false, true}) {
            Menu menu = opened(true);
            Player player(menu);
            if (keys) {
                for (int i = 0; i < 4; ++i) {
                    player.press(Key::kDown);
                }
                player.press(Key::kEnter);
            }
            CHECK(menu.changed());
            const core::Image image = menu.image(window);
            CHECK_FALSE(menu.changed());
            CHECK((image.width <= window.x && image.height <= window.y));
            CHECK((menu.left_top_px(window).x >= 0 && menu.left_top_px(window).y >= 0));
        }
    }
    Menu menu = opened();
    menu.image(kWindow);
    Player player(menu);
    CHECK_FALSE(player.move_to({1.0F, 1.0F}));
    CHECK_FALSE(menu.changed());
    player.press(Key::kDown);
    CHECK(menu.changed());
}

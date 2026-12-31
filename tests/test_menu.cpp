#include "engine/input/input_state.h"
#include "game/flight_plan.h"
#include "game/menu.h"
#include "world/terrain_function.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <chrono>
#include <filesystem>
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

const std::filesystem::path kAssets = std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets";

const std::vector<world::Airfield>& airports() {
    static const auto world = world::TerrainFunction::load(kAssets / "world").value();
    return world.airfields();
}

Menu make_menu(const game::CommandLine& options = {}) {
    return {game::Settings{}, game::flight_plan(options, airports()).value(), airports(),
            game::load_aircraft_choices(kAssets / "aircraft").value()};
}

enum class Shown { kLaunchScreen, kPause };

Menu opened(Shown shown = Shown::kLaunchScreen, bool may_restart = true) {
    Menu menu = make_menu();
    if (shown == Shown::kPause) {
        menu.open_pause(may_restart);
    } else {
        menu.open_launch_screen();
    }
    return menu;
}

/// Everything one click can do anywhere in the window.
std::set<Action> clicked_everywhere(Shown shown) {
    std::set<Action> actions;
    for (float y = 0.0F; y < static_cast<float>(kWindow.y); y += 8.0F) {
        Menu menu = opened(shown);
        Player player(menu);
        if (const auto action = player.click({kWindow.x / 2.0F, y})) {
            actions.insert(*action);
        }
    }
    return actions;
}

} // namespace

TEST_CASE("The launch screen leads from the airport to the flight", "[menu]") {
    Menu menu = opened();
    Player player(menu);
    CHECK(menu.plan().airport.ident == "BHAL");
    CHECK_FALSE(player.press(Key::kRight));
    CHECK(menu.plan().airport.ident == airports()[1].ident);

    CHECK_FALSE(player.press(Key::kDown)); // Aircraft.
    CHECK(menu.plan().aircraft_id == "f16c");

    CHECK_FALSE(player.press(Key::kDown));
    CHECK_FALSE(player.press(Key::kRight));
    CHECK(menu.plan().start == StartPlace::kStand);
    CHECK_FALSE(player.press(Key::kLeft));
    CHECK_FALSE(player.press(Key::kLeft));
    CHECK(menu.plan().start == StartPlace::kAir); // Round the end of the list.

    CHECK_FALSE(player.press(Key::kDown));
    std::set<std::chrono::minutes> times;
    for (int i = 0; i < 6; ++i) {
        CHECK_FALSE(player.press(Key::kRight));
        times.insert(menu.plan().local_time);
    }
    CHECK(times.size() == 6);
    CHECK(menu.plan().local_time == game::kDefaultLocalTime);

    CHECK_FALSE(player.press(Key::kDown));
    CHECK_FALSE(player.press(Key::kRight));
    CHECK(menu.settings().quality == rendering::GraphicsQuality::kHigh);
    CHECK_FALSE(player.press(Key::kDown));
    CHECK(player.press(Key::kRight) == Action::kVolume);
    CHECK(menu.settings().volume == Catch::Approx(0.8));
    CHECK_FALSE(player.press(Key::kDown));
    CHECK(player.press(Key::kEnter) == Action::kFullscreen);
    CHECK(menu.settings().fullscreen);

    CHECK_FALSE(player.press(Key::kDown));
    CHECK(player.press(Key::kEnter) == Action::kFly);
    CHECK_FALSE(player.press(Key::kDown)); // Keys.
    CHECK_FALSE(player.press(Key::kDown));
    CHECK(player.press(Key::kSpace) == Action::kQuit);
    CHECK_FALSE(player.press(Key::kDown)); // From the last line to the first.
    CHECK_FALSE(player.press(Key::kLeft));
    CHECK(menu.plan().airport.ident == "BHAL");
}

TEST_CASE("Every airport can be picked from the list", "[menu]") {
    CHECK(airports().size() == 22);
    for (std::size_t i = 0; i < airports().size(); ++i) {
        Menu menu = opened();
        Player player(menu);
        CHECK_FALSE(player.press(Key::kEnter)); // Opens the list, at the airport chosen so far.
        for (std::size_t step = 0; step < i; ++step) {
            CHECK_FALSE(player.press(Key::kDown));
        }
        CHECK(menu.plan().airport.ident == "BHAL"); // Looking is not choosing.
        CHECK_FALSE(player.press(Key::kEnter));
        CHECK(menu.plan().airport.ident == airports()[i].ident);
        CHECK_FALSE(player.press(Key::kRight)); // On the airport's line of the launch screen again.
        CHECK(menu.plan().airport.ident == airports()[(i + 1) % airports().size()].ident);
    }
}

TEST_CASE("The mouse picks from the list of airports", "[menu]") {
    std::set<std::string> picked;
    for (float y = 0.0F; y < static_cast<float>(kWindow.y); y += 8.0F) {
        Menu menu = opened();
        Player player(menu);
        player.press(Key::kEnter);
        CHECK_FALSE(player.click({kWindow.x / 2.0F, y}));
        picked.insert(menu.plan().airport.ident);
    }
    CHECK(picked.size() == airports().size());
}

TEST_CASE("An aircraft without a 3D model is shown but cannot be flown", "[menu]") {
    Menu menu = opened();
    Player player(menu);
    player.press(Key::kDown);
    for (const std::string id : {"f18c", "c172s", "da40ng", "f16c"}) {
        CAPTURE(id);
        player.press(Key::kRight);
        CHECK(menu.plan().aircraft_id == id);
        for (int i = 0; i < 6; ++i) {
            player.press(Key::kDown);
        }
        CHECK(player.press(Key::kEnter).has_value() == (id == "f16c"));
        for (int i = 0; i < 6; ++i) {
            player.press(Key::kUp);
        }
    }
}

TEST_CASE("The mouse reaches every action", "[menu]") {
    CHECK(clicked_everywhere(Shown::kLaunchScreen) ==
          std::set{Action::kFly, Action::kVolume, Action::kFullscreen, Action::kQuit});
    CHECK(clicked_everywhere(Shown::kPause) == std::set{Action::kResume, Action::kRestart,
                                                        Action::kLeaveFlight, Action::kVolume,
                                                        Action::kFullscreen, Action::kQuit});
}

TEST_CASE("A click beside the menu does nothing", "[menu]") {
    Menu menu = opened();
    Player player(menu);
    for (const glm::vec2 place :
         {glm::vec2(5.0F, 400.0F), glm::vec2(1275.0F, 400.0F), glm::vec2(640.0F, 3.0F)}) {
        CHECK_FALSE(player.click(place));
    }
    CHECK(menu.plan().airport.ident == "BHAL");
    CHECK(menu.plan().start == StartPlace::kRunway);
}

TEST_CASE("A time from the command line stays until it is changed", "[menu]") {
    for (const auto& [key, expected] :
         {std::pair{Key::kRight, 18 * 60 + 30}, std::pair{Key::kLeft, 17 * 60 + 45}}) {
        game::CommandLine options;
        options.local_time = std::chrono::minutes(18 * 60 + 7);
        Menu menu = make_menu(options);
        menu.open_launch_screen();
        Player player(menu);
        for (int i = 0; i < 3; ++i) {
            player.press(Key::kDown);
        }
        CHECK(menu.plan().local_time.count() == 18 * 60 + 7);
        player.press(key);
        CHECK(menu.plan().local_time.count() == expected);
    }
}

TEST_CASE("Escape goes back one step", "[menu]") {
    Menu paused = opened(Shown::kPause);
    Player player(paused);
    for (int i = 0; i < 5; ++i) {
        player.press(Key::kDown);
    }
    CHECK_FALSE(player.press(Key::kEnter)); // The page with the keys.
    CHECK_FALSE(player.press(Key::kEscape));
    CHECK(player.press(Key::kEscape) == Action::kResume);

    Menu first = opened();
    Player beginner(first);
    CHECK_FALSE(beginner.press(Key::kEscape)); // There is nothing to go back to.
    beginner.press(Key::kEnter);
    beginner.press(Key::kDown);
    CHECK_FALSE(beginner.press(Key::kEscape)); // Leaves the list without choosing.
    CHECK(first.plan().airport.ident == "BHAL");
}

TEST_CASE("A recorded flight can only be continued", "[menu]") {
    Menu menu = opened(Shown::kPause, false);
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
    menu.open_loading("the ground");
    CHECK(menu.is_open());
    CHECK(menu.changed());
    CHECK(menu.image(kWindow).width > 0);
    Player player(menu);
    for (const Key key : {Key::kEnter, Key::kEscape, Key::kDown, Key::kRight}) {
        CHECK_FALSE(player.press(key));
    }
    CHECK_FALSE(player.click({kWindow.x / 2.0F, kWindow.y / 2.0F}));
    CHECK(menu.plan().airport.ident == "BHAL");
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
        Menu paused = opened(Shown::kPause);
        check(paused);
        Menu menu = opened();
        Player player(menu);
        check(menu);
        player.press(Key::kEnter); // The airports.
        check(menu);
        player.press(Key::kEscape);
        for (int i = 0; i < 8; ++i) {
            player.press(Key::kDown);
        }
        player.press(Key::kEnter); // The keys.
        check(menu);
        menu.open_loading("the ground");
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

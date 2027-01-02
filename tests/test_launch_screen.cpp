#include "aircraft/stores.h"
#include "game/airfield_photo.h"
#include "game/launch_screen.h"
#include "world/terrain_function.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cctype>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <optional>
#include <set>
#include <string>
#include <vector>

using namespace circuit;
using game::LaunchScreen;
using game::StartPlace;
using input::Key;
using Action = LaunchScreen::Action;
using Page = LaunchScreen::Page;

namespace {

constexpr glm::uvec2 kWindow{1280, 800};
const std::filesystem::path kAssets = std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets";

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction function = world::TerrainFunction::load(kAssets / "world").value();
    return function;
}

/// A player in front of the screen, with a keyboard and a mouse, one event per frame.
struct Player {
    explicit Player(const game::CommandLine& options = {})
        : screen(game::Settings{}, game::flight_plan(options, terrain().airfields()).value(),
                 game::load_aircraft_choices(kAssets / "aircraft").value(), terrain(), logbook) {}

    std::optional<Action> frame() { return screen.update(input, window); }
    std::optional<Action> press(Key key) {
        input.begin_frame();
        input.set_key(key, true);
        const auto action = frame();
        input.begin_frame();
        input.set_key(key, false);
        CHECK_FALSE(frame());
        return action;
    }
    std::optional<Action> click(glm::vec2 at) {
        input.begin_frame();
        input.set_pointer(at);
        CHECK_FALSE(frame());
        input.begin_frame();
        input.set_orbit_button(true);
        const auto action = frame();
        input.begin_frame();
        input.set_orbit_button(false);
        CHECK_FALSE(frame());
        return action;
    }
    /// Steps until the panels say so.
    /// In capitals or not.
    bool shows(std::string_view text) const {
        const auto alike = [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
        };
        return std::ranges::any_of(screen.panels(), [&](const game::UiPanel& panel) {
            return std::ranges::any_of(
                panel.elements, [&](const auto& each) { return std::ranges::equal(each.text, text, alike); });
        });
    }

    game::Logbook logbook;
    LaunchScreen screen;
    input::InputState input;
    glm::uvec2 window = kWindow;
};

/// Everything one click can do anywhere on a page.
std::set<Action> clicked_everywhere(Page page) {
    std::set<Action> actions;
    Player player;
    for (float y = 4.0F; y < static_cast<float>(kWindow.y); y += 17.0F) {
        for (float x = 4.0F; x < static_cast<float>(kWindow.x); x += 150.0F) {
            player.screen.show(page);
            player.frame();
            if (const auto action = player.click({x, y})) {
                actions.insert(*action);
            }
        }
    }
    return actions;
}

} // namespace

TEST_CASE("Enter flies at once", "[launch]") {
    Player player;
    player.frame();
    CHECK(player.press(Key::kEnter) == Action::kFly);
    CHECK(player.screen.plan().airport.ident == "BHAL");
}

TEST_CASE("Arrow keys choose the airfield, the start and the time", "[launch]") {
    Player player;
    player.frame();
    CHECK_FALSE(player.press(Key::kDown)); // From Fly, the last one, to the first.
    CHECK_FALSE(player.press(Key::kRight));
    CHECK(player.screen.plan().airport.ident == terrain().airfields()[1].ident);
    CHECK_FALSE(player.press(Key::kLeft));
    CHECK_FALSE(player.press(Key::kLeft));
    CHECK(player.screen.plan().airport.ident == terrain().airfields().back().ident);
    CHECK_FALSE(player.press(Key::kDown));
    CHECK_FALSE(player.press(Key::kRight));
    CHECK(player.screen.plan().start == StartPlace::kStand);
    CHECK_FALSE(player.press(Key::kLeft));
    CHECK_FALSE(player.press(Key::kLeft));
    CHECK(player.screen.plan().start == StartPlace::kAir);
    CHECK_FALSE(player.press(Key::kDown));
    std::set<std::chrono::minutes> times;
    for (int i = 0; i < 6; ++i) {
        CHECK_FALSE(player.press(Key::kRight));
        times.insert(player.screen.plan().local_time);
    }
    CHECK(times.size() == 6);
    CHECK(player.screen.plan().local_time == game::kDefaultLocalTime);
    CHECK_FALSE(player.press(Key::kDown));
    CHECK(player.press(Key::kSpace) == Action::kFly);
}

TEST_CASE("A time from the command line stays until it is changed", "[launch]") {
    for (const auto& [key, expected] :
         {std::pair{Key::kRight, 18 * 60 + 30}, std::pair{Key::kLeft, 17 * 60 + 45}}) {
        game::CommandLine options;
        options.local_time = std::chrono::minutes(18 * 60 + 7);
        Player player(options);
        player.frame();
        for (int i = 0; i < 3; ++i) {
            player.press(Key::kDown);
        }
        CHECK(player.screen.plan().local_time.count() == 18 * 60 + 7);
        player.press(key);
        CHECK(player.screen.plan().local_time.count() == expected);
    }
}

TEST_CASE("Clicking the map chooses an airfield", "[launch]") {
    Player first;
    first.frame();
    // The chart is the first picture, with the airfield of departure in the middle.
    const auto has_picture = [](const game::UiPanel& each) {
        return std::ranges::any_of(each.elements,
                                   [](const auto& element) { return element.picture != nullptr; });
    };
    const auto found = std::ranges::find_if(first.screen.panels(), has_picture);
    REQUIRE(found != first.screen.panels().end());
    const game::UiPanel& panel = *found;
    const auto chart = std::ranges::find(panel.elements, game::UiPanel::Element::Kind::kPicture,
                                         &game::UiPanel::Element::kind);
    const glm::dvec2 size(chart->picture->width, chart->picture->height);
    const glm::dvec2 middle = glm::dvec2(panel.left_top_px) + glm::dvec2(chart->from) + size / 2.0;
    int clicked = 0;
    for (const world::Airfield& field : terrain().airfields()) {
        const glm::dvec2 off = (field.centre_km - first.screen.plan().airport.centre_km) * size.x / 420.0;
        if (std::abs(off.x) < size.x / 2.0 && std::abs(off.y) < size.y / 2.0) {
            CAPTURE(field.ident);
            Player player;
            player.frame();
            CHECK_FALSE(player.click(middle + off));
            CHECK(player.screen.plan().airport.ident == field.ident);
            ++clicked;
        }
    }
    CHECK(clicked >= 8);
}

TEST_CASE("A preset hangs its stores and each station can be changed", "[launch]") {
    Player player;
    player.press(Key::k2);
    REQUIRE(player.screen.page() == Page::kAircraft);
    const auto presets = aircraft::loadout_presets();
    for (int i = 0; i < 9; ++i) { // Seven aircraft, then the second load.
        player.press(Key::kDown);
    }
    player.press(Key::kEnter);
    CHECK(player.screen.plan().loadout == presets[1].loadout);
    CHECK(player.shows(presets[1].name));
    for (std::size_t i = 1; i < presets.size(); ++i) { // Past the other loads to station 1.
        player.press(Key::kDown);
    }
    CHECK(player.screen.plan().loadout == presets[1].loadout);
    player.press(Key::kRight);
    CHECK_FALSE(player.screen.plan().loadout == presets[1].loadout);
    CHECK(player.shows("STORES"));
    player.press(Key::kLeft);
    CHECK(player.screen.plan().loadout == presets[1].loadout);
}

TEST_CASE("An overloaded aircraft stays on the ground", "[launch]") {
    game::CommandLine options;
    options.loadout = aircraft::loadout_from_text("1=AIM-120C,2=AIM-120C,8=AIM-120C,9=AIM-120C,3=GBU-24,4="
                                                  "GBU-24,5=TANK300,6=GBU-24,7=GBU-24,CFT=CFT")
                          .value();
    Player player(options);
    player.frame();
    CHECK_FALSE(player.screen.ready());
    CHECK_FALSE(player.press(Key::kEnter));
}

TEST_CASE("An aircraft without a 3D model is shown but cannot be flown", "[launch]") {
    Player player;
    player.press(Key::k2);
    for (const std::string id : {"f16c", "f22a", "f18c", "f35a", "f15e", "c172s", "da40ng"}) {
        CAPTURE(id);
        player.press(Key::kDown);
        player.press(Key::kEnter);
        CHECK(player.screen.plan().aircraft_id == id);
        CHECK(player.screen.ready() ==
              (id == "f16c" || id == "f22a" || id == "f18c" || id == "f35a" || id == "f15e"));
    }
}

TEST_CASE("Another aircraft comes with its own stores", "[launch]") {
    Player player;
    player.press(Key::k2);
    player.press(Key::kDown);
    player.press(Key::kDown);
    player.press(Key::kEnter);
    REQUIRE(player.screen.plan().aircraft_id == "f22a");
    CHECK(player.screen.plan().loadout.carriage().aircraft_id == "f22a");
    CHECK(player.screen.plan().loadout.count("AIM-120C") == 6);
    CHECK_FALSE(player.shows("STORES CONFIG")); // That switch is the F-16C's.
    player.press(Key::kUp);
    player.press(Key::kEnter);
    CHECK(player.screen.plan().loadout.carriage().aircraft_id == "f16c");
    CHECK(player.shows("STORES CONFIG"));
}

TEST_CASE("The mouse reaches every page and action", "[launch]") {
    CHECK(clicked_everywhere(Page::kMission) == std::set{Action::kFly});
    CHECK(clicked_everywhere(Page::kSetup) ==
          std::set{Action::kFly, Action::kVolume, Action::kFullscreen, Action::kQuit});
    std::set<Page> pages;
    Player player;
    player.frame();
    for (float x = 4.0F; x < static_cast<float>(kWindow.x); x += 30.0F) {
        player.click({x, 28.0F});
        pages.insert(player.screen.page());
    }
    CHECK(pages.size() == 6);
}

TEST_CASE("Settings and callsign change on their pages", "[launch]") {
    Player player;
    player.press(Key::k4);
    player.press(Key::kDown);
    player.press(Key::kRight);
    CHECK(player.screen.settings().quality == rendering::GraphicsQuality::kHigh);
    player.press(Key::kDown);
    CHECK(player.press(Key::kRight) == Action::kVolume);
    CHECK(player.screen.settings().volume == Catch::Approx(0.8));
    player.press(Key::kDown);
    CHECK(player.press(Key::kEnter) == Action::kFullscreen);
    CHECK(player.screen.settings().fullscreen);
    player.press(Key::kDown);
    player.press(Key::kRight);
    CHECK(player.screen.settings().tinted_visor);
    CHECK(player.shows("TINTED"));
    player.press(Key::kDown);
    player.press(Key::kRight);
    CHECK(player.screen.settings().clouds == game::CloudCover::kBroken);
    CHECK(player.shows("BROKEN"));
    player.press(Key::k3);
    player.press(Key::kDown);
    player.press(Key::kRight);
    CHECK(player.logbook.callsign == "COBRA 1");
    CHECK(player.shows("COBRA 1"));
}

TEST_CASE("The model turns under the mouse, but not under the panels", "[launch]") {
    Player player;
    player.press(Key::k2);
    const auto drag = [&](glm::vec2 from) {
        player.input.begin_frame();
        player.input.set_pointer(from);
        player.input.set_orbit_button(true);
        player.frame();
        player.input.begin_frame();
        player.input.set_pointer(from + glm::vec2(50.0F, 0.0F));
        player.input.add_mouse_motion({50.0F, 0.0F});
        player.frame();
        player.input.begin_frame();
        player.input.set_orbit_button(false);
        player.frame();
    };
    const double before = player.screen.orbit().yaw_rad;
    drag({1200.0F, 640.0F});
    CHECK(player.screen.orbit().yaw_rad == before);
    drag({640.0F, 400.0F});
    CHECK(player.screen.orbit().yaw_rad != before);
    player.input.begin_frame();
    player.input.add_wheel(100.0F);
    player.input.set_pointer({640.0F, 400.0F});
    player.frame();
    CHECK(player.screen.orbit().distance_m > 8.0); // Outside of the aircraft, which is 15 m long.
}

TEST_CASE("Panels lie inside every window and change only when something does", "[launch]") {
    for (const glm::uvec2 window :
         {glm::uvec2(320, 240), glm::uvec2(1280, 800), glm::uvec2(800, 2000), glm::uvec2(3840, 2160)}) {
        Player player;
        player.window = window;
        for (const Page page : {Page::kMission, Page::kAircraft, Page::kPilot, Page::kSetup, Page::kOnline}) {
            CAPTURE(window.x, window.y, static_cast<int>(page));
            player.screen.show(page);
            player.frame();
            for (const game::UiPanel& panel : player.screen.panels()) {
                if (panel.elements.empty()) {
                    continue;
                }
                CHECK((panel.left_top_px.x >= 0 && panel.left_top_px.y >= 0));
                CHECK(panel.left_top_px.x + static_cast<int>(panel.size_px.x) <= static_cast<int>(window.x));
                CHECK(panel.left_top_px.y + static_cast<int>(panel.size_px.y) <= static_cast<int>(window.y));
            }
        }
    }
    Player player;
    for (int i = 0; i < 400; ++i) { // The chart and the photo arrive.
        player.input.begin_frame();
        player.frame();
    }
    const auto before = player.screen.panels();
    player.frame();
    CHECK(player.screen.panels() == before);
}

TEST_CASE("The photo of an airfield shows all of its runway", "[launch]") {
    for (const world::Airfield& field : terrain().airfields()) {
        CAPTURE(field.ident);
        constexpr glm::uvec2 kSize(240, 135);
        game::AirfieldPhoto photo(terrain());
        photo.request(field, kSize);
        CHECK_FALSE(photo.image());
        for (const double end : {-0.5, 0.5}) {
            const glm::vec2 px = photo.px_from_field({0.0, end * field.length_m}, 0.0);
            CHECK((px.x > 0.0F && px.y > 0.0F && px.x < 240.0F && px.y < 135.0F));
        }
        while (!photo.work(std::chrono::milliseconds(50))) {
        }
        REQUIRE(photo.image());
        // Dark asphalt a little beside the centreline, in front of the middle.
        const glm::ivec2 at(photo.px_from_field({field.apron_side * 9.0, -0.2 * field.length_m}, 0.0));
        const std::size_t i = 4 * (static_cast<std::size_t>(at.y) * kSize.x + static_cast<std::size_t>(at.x));
        CHECK(photo.image()->rgba.at(i) < 120);
    }
}

TEST_CASE("Following the head is offered only where it can work", "[launch]") {
    Player player;
    player.press(Key::k4);
    CHECK_FALSE(player.shows("HEADPHONES TURN HEAD"));
    player.screen.offer_head_tracking("WAITING FOR HEADPHONES");
    player.frame();
    CHECK(player.shows("HEADPHONES TURN HEAD"));
    CHECK(player.shows("WAITING FOR HEADPHONES"));
    for (int i = 0; i < 6; ++i) {
        player.press(Key::kDown);
    }
    player.press(Key::kRight);
    player.press(Key::kRight);
    CHECK(player.screen.settings().head_tracking_gain == 2.0);
    for (int i = 0; i < 3; ++i) {
        player.press(Key::kRight);
    }
    CHECK(player.screen.settings().head_tracking_gain == 0.0);
}

TEST_CASE("The launch screen has a page for the controls", "[launch][controls]") {
    Player player;
    player.press(Key::k6);
    CHECK(player.screen.page() == Page::kControls);
    CHECK(player.shows("Nose up"));
    player.press(Key::kEnter);
    CHECK(player.shows("Press a key or button"));
    // A number does not lead to another page now.
    player.input.begin_frame();
    player.input.set_key(Key::k1, true);
    player.input.set_button({input::Button::Device::kKeyboard, 30}, true);
    player.frame();
    player.input.release_all();
    CHECK(player.screen.page() == Page::kControls);
    CHECK(player.screen.settings().controls.button(0, game::ControlColumn::kKeyboard) ==
          input::Button{input::Button::Device::kKeyboard, 30});
    // A gamepad turns the pages with its shoulders.
    player.press(Key::kRightBracket);
    CHECK(player.screen.page() == Page::kMission);
    player.press(Key::kLeftBracket);
    CHECK(player.screen.page() == Page::kControls);
}

TEST_CASE("The microphone of the radio can be chosen", "[launch][radio]") {
    Player player;
    player.press(Key::k4);
    CHECK_FALSE(player.shows("MICROPHONE")); // There is none.
    player.screen.offer_microphones(
        {"Built-in", "Kim\xE2\x80\x99s AirPods with a very long name of their own"});
    player.frame();
    CHECK(player.shows("MICROPHONE"));
    CHECK(player.shows("SYSTEM'S CHOICE"));
    for (int i = 0; i < 6; ++i) {
        player.press(Key::kDown);
    }
    player.press(Key::kRight);
    CHECK(player.screen.settings().microphone == "Built-in");
    CHECK(player.shows("BUILT-IN"));
    player.press(Key::kRight);
    CHECK(player.screen.settings().microphone.starts_with("Kim"));
    CHECK(player.shows("KIMS AIRPODS WITH A VERY"));
    player.press(Key::kRight);
    CHECK(player.screen.settings().microphone.empty());
}

TEST_CASE("Only an aircraft with a launch bar starts on the carrier", "[launch][carrier]") {
    game::CommandLine options;
    options.aircraft = "f18c";
    options.start = StartPlace::kAir;
    Player player(options);
    player.frame();
    player.press(Key::kDown); // From Fly to the airfield,
    player.press(Key::kDown); // and to the start.
    player.press(Key::kRight);
    CHECK(player.screen.plan().start == StartPlace::kCarrier);
    CHECK(player.shows("ON THE CARRIER"));
    CHECK(player.press(Key::kEnter) == std::nullopt); // Enter takes the next one.
    CHECK(player.screen.plan().start == StartPlace::kRunway);
    player.press(Key::kLeft);
    REQUIRE(player.screen.plan().start == StartPlace::kCarrier);

    // Another aircraft goes back to the runway, also when the command line asks for both.
    player.press(Key::k2);
    player.press(Key::kDown);
    player.press(Key::kEnter);
    REQUIRE(player.screen.plan().aircraft_id != "f18c");
    CHECK(player.screen.plan().start == StartPlace::kRunway);
    options.aircraft = "f16c";
    options.start = StartPlace::kCarrier;
    CHECK(Player(options).screen.plan().start == StartPlace::kRunway);
}

namespace {

game::OnlineView in_a_game(net::Team team, bool leads) {
    game::OnlineView view;
    view.active = view.joined = true;
    view.leads = leads;
    view.status = "You are in the game, 2 pilots";
    view.code = "ABCDE-FGHJK-MNPQR-STVWX";
    view.own_id = 2;
    view.roster.conditions.local_time_min = 21 * 60;
    view.roster.players = {{1, {"ICE", net::Team::kRed, "f22a", "RVOL"}, 912},
                           {2, {"VIPER 1", team, "f16c", "BHAL"}, 0}};
    return view;
}

} // namespace

TEST_CASE("A name and an invitation are typed", "[launch]") {
    Player player;
    player.press(Key::k5);
    REQUIRE(player.screen.page() == Page::kOnline);
    CHECK_FALSE(player.screen.wants_text());
    player.press(Key::kDown); // From the last one around to the first: the callsign.
    REQUIRE(player.screen.wants_text());
    const auto type = [&](std::string_view text, Key key = Key::kCount) {
        player.input.begin_frame();
        player.input.add_text(text);
        if (key != Key::kCount) {
            player.input.set_key(key, true);
        }
        const auto action = player.frame();
        player.input.begin_frame();
        player.input.release_all();
        player.frame();
        return action;
    };
    for (std::size_t i = 0; i < 7; ++i) {
        type("\b");
    }
    // These keys mean something else when nothing is written: another page, the next line, press.
    type("m", Key::kM);
    type("a", Key::kA);
    type("v", Key::kV);
    type(" ", Key::kSpace);
    type("1", Key::k1);
    type("=\n", Key::kEquals); // Would break the logbook's file.
    CHECK(player.screen.page() == Page::kOnline);
    CHECK(player.logbook.callsign == "MAV 1");
    CHECK(type("", Key::kEnter) == std::nullopt);
    CHECK_FALSE(player.screen.wants_text());
    CHECK(player.shows("MAV 1"));

    for (int i = 0; i < 5; ++i) { // Callsign, both teams, hosting, invitation.
        player.press(Key::kDown);
    }
    REQUIRE(player.screen.wants_text());
    CHECK(type("abcde-fghjk", Key::kEnter) == Action::kJoin);
    CHECK(player.screen.invitation() == "abcde-fghjk");
    CHECK(player.logbook.callsign == "MAV 1");
    player.screen.set_invitation("7ZZZZ");
    CHECK(player.screen.invitation() == "7ZZZZ");
}

TEST_CASE("The mouse hosts, joins, copies and leaves", "[launch]") {
    CHECK(clicked_everywhere(Page::kOnline) == std::set{Action::kFly, Action::kHost, Action::kJoin});
    Player player;
    player.screen.show(Page::kOnline);
    player.screen.set_online(in_a_game(net::Team::kBlue, true));
    std::set<Action> actions;
    for (float y = 60.0F; y < 700.0F; y += 11.0F) {
        if (const auto action = player.click({200.0F, y})) {
            actions.insert(*action);
        }
    }
    CHECK(actions == std::set{Action::kCopyInvitation, Action::kLeave});
    CHECK(player.shows("RVOL") == false); // It stands beside the aircraft:
    CHECK(player.shows("F22A RVOL"));
    CHECK(player.shows("912"));
}

TEST_CASE("Joining a team leads to its friends and the host's time", "[launch]") {
    Player player;
    player.frame();
    player.screen.set_team(net::Team::kRed);
    player.screen.set_online(in_a_game(net::Team::kRed, false));
    CHECK(player.screen.plan().airport.ident == "RVOL");
    CHECK(player.screen.plan().local_time == std::chrono::hours(21));
    // Another field can be chosen, but not another time.
    player.screen.show(Page::kMission);
    player.frame();
    for (int i = 0; i < 4; ++i) {
        player.press(Key::kDown);
        player.press(Key::kRight);
        player.screen.set_online(in_a_game(net::Team::kRed, false));
    }
    CHECK(player.screen.plan().airport.ident != "RVOL");
    CHECK(player.screen.plan().local_time == std::chrono::hours(21));
}

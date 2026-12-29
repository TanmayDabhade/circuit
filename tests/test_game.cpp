#include "engine/input/input_state.h"
#include "game/command_line.h"
#include "game/flight_controls.h"
#include "game/frame_statistics.h"
#include "game/orbit_camera.h"
#include "game/settings.h"

#include <catch_amalgamated.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <glm/geometric.hpp>
#include <optional>
#include <string_view>
#include <vector>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using input::Key;

namespace {

core::Result<game::CommandLine> parse(std::vector<std::string_view> arguments) {
    return game::parse_command_line(arguments);
}

} // namespace

TEST_CASE("Command line options", "[game]") {
    const auto line = parse({"--headless", "--size", "640x360", "--quality", "low", "--view", "top",
                             "--controls", "1,-0.5,0", "--screenshot", "a b.png"});
    REQUIRE(line);
    CHECK(line.value().headless);
    CHECK(line.value().frames == 10);
    CHECK(line.value().size == glm::uvec2(640, 360));
    CHECK(line.value().quality == rendering::GraphicsQuality::kLow);
    CHECK(line.value().held_controls->roll == -0.5);
    CHECK(line.value().screenshot == "a b.png");
}

TEST_CASE("Command line mistakes are reported", "[game]") {
    CHECK_FALSE(parse({"--sise", "1x1"}));
    CHECK_FALSE(parse({"--size", "640"}));
    CHECK_FALSE(parse({"--size", "0x10"}));
    CHECK_FALSE(parse({"--frames", "-1"}));
    CHECK_FALSE(parse({"--frames", "9999999999"}));
    CHECK_FALSE(parse({"--view", "inside"}));
    CHECK_FALSE(parse({"--controls", "1,2"}));
    CHECK_FALSE(parse({"--screenshot"}));
}

TEST_CASE("Losing focus releases held keys", "[input]") {
    input::InputState input;
    input.set_key(Key::kDown, true);
    CHECK(input.pressed(Key::kDown));
    CHECK(game::flight_controls(input).pitch == 1.0);
    input.begin_frame();
    input.set_key(Key::kDown, true); // Key repeat is not a new press.
    CHECK_FALSE(input.pressed(Key::kDown));
    CHECK(input.down(Key::kDown));
    input.release_all();
    CHECK(game::flight_controls(input).pitch == 0.0);
}

TEST_CASE("Orbit camera looks at the subject and stays above ground", "[camera]") {
    const glm::dvec3 subject(3.0, 1.6, -40.0);
    game::OrbitCamera camera(subject);
    camera.select_view("left");
    CHECK(camera.position().x < subject.x - 15.0); // The aircraft faces north, so its left is west.
    const glm::dvec4 seen = glm::inverse(camera.view().render_from_camera) * glm::dvec4(subject, 1.0);
    CHECK_THAT(seen.x, WithinAbs(0.0, 1e-9));
    CHECK_THAT(seen.y, WithinAbs(0.0, 1e-9));
    CHECK(seen.z < -15.0);

    input::InputState drag;
    drag.set_orbit_button(true);
    drag.add_mouse_motion({0.0F, -10000.0F});
    camera.update(drag, 0.016);
    CHECK(camera.position().y > 0.39);
}

TEST_CASE("Settings are created, read back and validated", "[game]") {
    const auto path = std::filesystem::temp_directory_path() / "circuit_test_settings.cfg";
    std::filesystem::remove(path);
    CHECK(game::load_settings(path));
    CHECK(std::filesystem::exists(path));
    REQUIRE(game::load_settings(path));
    CHECK(game::load_settings(path).value().window_size == glm::uvec2(1280, 800));
    std::ofstream(path) << "window.width = 1\nwindow.height = 1\nwindow.fullscreen = false\n"
                           "graphics.quality = low\n";
    CHECK_FALSE(game::load_settings(path));
    std::filesystem::remove(path);
}

TEST_CASE("Frame statistics report once per second", "[game]") {
    game::FrameStatistics statistics;
    std::optional<game::FrameStatistics::Summary> summary;
    int frames = 0;
    while (!summary) {
        summary = statistics.add(std::chrono::milliseconds(++frames == 10 ? 50 : 20));
    }
    CHECK_THAT(summary->worst_ms, WithinAbs(50.0, 1e-9));
    CHECK(summary->frames_per_second > 45.0);
}

#include "game/hud.h"
#include "game/text_canvas.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cstddef>
#include <map>
#include <string>
#include <vector>

using namespace circuit;
using game::TextCanvas;

namespace {

constexpr game::TextColor kWhite{};
constexpr float kCapitalPx = 24.0F;

/// The character alone, 60 x 60 pixels with its corner at (20, 15), as opacities.
std::vector<int> drawn(char character) {
    TextCanvas canvas({60, 60});
    canvas.write({20.0F, 15.0F}, kCapitalPx, std::string(1, character), kWhite);
    std::vector<int> opacity;
    for (std::size_t i = 3; i < canvas.image().rgba.size(); i += 4) {
        opacity.push_back(canvas.image().rgba[i]);
    }
    return opacity;
}

} // namespace

TEST_CASE("Every printable character has its own shape, inside its place", "[text]") {
    std::map<std::vector<int>, char> seen;
    const std::vector<int> unknown = drawn('\x01');
    for (char character = '!'; character <= '~'; ++character) {
        CAPTURE(character);
        const std::vector<int> shape = drawn(character);
        if (std::string_view("#$&*@\\^`{}~").find(character) != std::string_view::npos) {
            CHECK(shape == unknown); // Not needed so far; the box shows it.
            continue;
        }
        CHECK(shape != unknown);
        CHECK(seen.emplace(shape, character).second);
        const auto width = static_cast<int>(game::text_width_px(std::string(1, character), kCapitalPx));
        int ink = 0;
        for (int y = 0; y < 60; ++y) {
            for (int x = 0; x < 60; ++x) {
                if (shape[static_cast<std::size_t>(y * 60 + x)] > 0) {
                    ++ink;
                    // Between its neighbours, from just above the capitals to the end of the descenders.
                    REQUIRE((x >= 20 && x <= 20 + width));
                    REQUIRE((y >= 15 - 5 && y <= 15 + 24 + 8 + 3));
                }
            }
        }
        CHECK(ink >= 4);
    }
}

TEST_CASE("Digits are equally wide", "[text]") {
    for (char digit = '1'; digit <= '9'; ++digit) {
        CHECK(game::text_width_px(std::string(1, digit), 12.0F) == game::text_width_px("0", 12.0F));
    }
}

TEST_CASE("Drawing outside the canvas is cut off", "[text]") {
    TextCanvas canvas({20, 10});
    canvas.write({-15.0F, -8.0F}, 30.0F, "WWW", kWhite);
    canvas.fill({-5.0F, 8.0F}, {500.0F, 500.0F}, {0.0F, 0.0F, 1.0F, 1.0F});
    const auto& last = canvas.image().rgba;
    CHECK(last.size() == 800);
    CHECK((last[796] == 0 && last[798] == 255 && last[799] == 255));
}

TEST_CASE("Half-covered colours mix like paint on glass", "[text]") {
    TextCanvas canvas({1, 1});
    canvas.fill({0.0F, 0.0F}, {1.0F, 1.0F}, {1.0F, 0.0F, 0.0F, 0.5F});
    canvas.fill({0.0F, 0.0F}, {1.0F, 1.0F}, {0.0F, 0.0F, 1.0F, 0.5F});
    const auto& pixel = canvas.image().rgba;
    // Porter and Duff's "over": alpha 0.5 + 0.5 * 0.5, red 0.25 / 0.75, blue 0.5 / 0.75. Each fill rounds to
    // 1/255.
    CHECK(std::abs(pixel[0] - 85) <= 1);
    CHECK(std::abs(pixel[2] - 170) <= 1);
    CHECK(std::abs(pixel[3] - 191) <= 1);
}

TEST_CASE("Long text breaks at spaces", "[text]") {
    const std::string text = "Turn left to heading 270, descend to 1500 ft, slow to 180 kt";
    const auto lines = game::wrapped(text, 16.0F, 300.0F);
    REQUIRE(lines.size() > 1);
    std::string joined;
    for (const std::string& line : lines) {
        CHECK(game::text_width_px(line, 16.0F) <= 300.0F);
        joined += (joined.empty() ? "" : " ") + line;
    }
    CHECK(joined == text);
    CHECK(game::wrapped("  ", 16.0F, 300.0F).empty());
    CHECK(game::wrapped("Unbreakable", 16.0F, 10.0F).size() == 1);
}

TEST_CASE("The text over the picture fits every window", "[hud]") {
    // The default window, the same at 2x scale, the smallest the settings allow, a wide one and 4K.
    for (const glm::uvec2 window :
         {glm::uvec2{1280, 800}, {2560, 1600}, {640, 400}, {3440, 1440}, {3840, 2160}}) {
        CAPTURE(window.x, window.y);
        const float capital = game::hud_capital_px(window);
        CHECK(capital >= 11.0F);
        CHECK(capital >= static_cast<float>(window.y) / 51.0F);
        const auto readout = game::readout_image({0.0, 0.0, 0.0, 0, 0.0, 0.0}, window);
        const auto fast = game::readout_image({1234.0, 59999.0, 0.0, 270, 0.0, 0.0}, window);
        CHECK((readout.width == fast.width && readout.height == fast.height));
        CHECK(readout.rgba != fast.rgba);
        const auto statistics = game::statistics_image({59.9, 16.7, 1200.4}, window);
        const auto message = game::message_image(
            "Landed: hard but safe, 1000 ft/min, 100 m from the centreline, 1000 points", false, window);
        // One margin of a capital's height at each edge and beside the message in the middle.
        const auto margin = static_cast<unsigned>(capital);
        CHECK(message.width <= window.x / 2 + 1);
        CHECK(margin + std::max(readout.width, statistics.width) <= (window.x - message.width) / 2);
        CHECK(message.height < window.y / 4);
    }
}

TEST_CASE("Urgent messages look different", "[hud]") {
    const glm::uvec2 window{1280, 800};
    const auto calm = game::message_image("STALL", false, window);
    const auto urgent = game::message_image("STALL", true, window);
    CHECK(calm.width == urgent.width);
    CHECK(calm.rgba != urgent.rgba);
}

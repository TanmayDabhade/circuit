#include "engine/core/stroke_font.h"
#include "game/text_canvas.h"
#include "game/ui_panel.h"

#include <array>
#include <catch_amalgamated.hpp>
#include <numbers>
#include <string>

using namespace circuit;
using game::TextCanvas;
using game::Weight;

namespace {

/// How many pixels are covered, in parts.
double area_px(const TextCanvas& canvas) {
    double sum = 0.0;
    for (std::size_t i = 3; i < canvas.image().rgba.size(); i += 4) {
        sum += canvas.image().rgba[i] / 255.0;
    }
    return sum;
}
double alpha_at(const TextCanvas& canvas, std::size_t x, std::size_t y) {
    return canvas.image().rgba[4 * (y * canvas.image().width + x) + 3] / 255.0;
}

} // namespace

TEST_CASE("A shape covers each pixel by the part inside", "[typeface]") {
    TextCanvas canvas({20, 20});
    // Its corners are between pixels, its area is half of 11 x 9, and it runs the other way round.
    const std::array<glm::vec2, 3> triangle{{{3.25F, 4.5F}, {3.25F, 13.5F}, {14.25F, 13.5F}}};
    canvas.shape(triangle, {});
    // 256 steps of each pixel on the edge: at most 30 of them, half a step off.
    CHECK(area_px(canvas) == Catch::Approx(49.5).margin(30 * 0.5 / 255.0));
    CHECK(alpha_at(canvas, 5, 12) == 1.0);
    CHECK(alpha_at(canvas, 3, 12) == Catch::Approx(0.75).margin(1.0 / 255.0));
    CHECK(alpha_at(canvas, 2, 12) == 0.0);

    TextCanvas dented({20, 20});
    // An arrow head, which is not convex: 12 x 10 / 2 without 4 x 10 / 2.
    const std::array<glm::vec2, 4> arrow{{{2.0F, 2.0F}, {14.0F, 7.0F}, {2.0F, 12.0F}, {6.0F, 7.0F}}};
    dented.shape(arrow, {});
    CHECK(area_px(dented) == Catch::Approx(40.0).margin(60 * 0.5 / 255.0));
    CHECK(alpha_at(dented, 3, 7) == 0.0);

    TextCanvas cut({8, 8});
    const std::array<glm::vec2, 4> beyond{
        {{-30.0F, -30.0F}, {40.0F, -30.0F}, {40.0F, 40.0F}, {-30.0F, 40.0F}}};
    cut.shape(beyond, {});
    CHECK(area_px(cut) == 64.0);
}

TEST_CASE("Round corners take away what a circle leaves of its square", "[typeface]") {
    TextCanvas canvas({40, 30});
    canvas.fill_round({4.0F, 5.0F}, {34.0F, 25.0F}, 6.0F, {});
    // The edge of the circles is a ramp one pixel wide, which is good to a hundredth of its length.
    CHECK(area_px(canvas) ==
          Catch::Approx(600.0 - (4.0 - std::numbers::pi) * 36.0).margin(0.02 * 2.0 * std::numbers::pi * 6.0));
    CHECK(alpha_at(canvas, 4, 5) == 0.0);
    CHECK(alpha_at(canvas, 20, 5) == 1.0);
}

TEST_CASE("Letters stand where they are told and are as wide as they say", "[typeface]") {
    for (const Weight weight : {Weight::kRegular, Weight::kStrong}) {
        for (const float capital : {9.0F, 14.0F, 33.0F}) {
            TextCanvas canvas({64, 64});
            canvas.print({10.0F, 12.0F}, capital, "H", {}, weight);
            std::size_t top = 64;
            std::size_t bottom = 0;
            std::size_t right = 0;
            for (std::size_t y = 0; y < 64; ++y) {
                for (std::size_t x = 0; x < 64; ++x) {
                    if (alpha_at(canvas, x, y) > 0.5) {
                        top = std::min(top, y);
                        bottom = std::max(bottom, y);
                        right = std::max(right, x);
                    }
                }
            }
            CHECK(top == 12);
            CHECK(static_cast<float>(bottom + 1) == 12.0F + capital);
            CHECK(static_cast<float>(right) < 10.0F + game::print_width_px("H", capital, weight));
        }
        for (const char digit : std::string("023456789")) {
            CHECK(game::print_width_px(std::string(1, digit), 10.0F, weight) ==
                  game::print_width_px("1", 10.0F, weight));
        }
        CHECK(game::print_width_px(std::string(1, core::kSlashedZero), 10.0F, weight) ==
              game::print_width_px("0", 10.0F, weight));
    }
    CHECK(game::print_width_px("", 10.0F) == 0.0F);
    CHECK(game::print_width_px("\xC3", 10.0F) == game::print_width_px("?", 10.0F));
}

TEST_CASE("Lines of print break at spaces and fit", "[typeface]") {
    const auto lines = game::wrapped_print("Graphics and clouds apply to the next flight", 10.0F, 120.0F);
    REQUIRE(lines.size() > 1);
    std::string joined;
    for (const std::string& line : lines) {
        CHECK(game::print_width_px(line, 10.0F) <= 120.0F);
        joined += (joined.empty() ? "" : " ") + line;
    }
    CHECK(joined == "Graphics and clouds apply to the next flight");
}

TEST_CASE("Every symbol is drawn within its square", "[typeface]") {
    for (int i = 0; i <= static_cast<int>(game::Symbol::kOnward); ++i) {
        TextCanvas canvas({60, 60});
        game::draw(canvas, static_cast<game::Symbol>(i), {30.0F, 30.0F}, 30.0F, {});
        CHECK(area_px(canvas) > 50.0);
        double outside = 0.0;
        for (std::size_t y = 0; y < 60; ++y) {
            for (std::size_t x = 0; x < 60; ++x) {
                outside += x < 14 || y < 14 || x > 45 || y > 45 ? alpha_at(canvas, x, y) : 0.0;
            }
        }
        INFO(i);
        CHECK(outside == 0.0);
    }
}

#include "engine/rendering/clouds.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <cstddef>
#include <cstdlib>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr rendering::CloudLayer kLayer{0.5, 1000.0, 3000.0};

} // namespace

TEST_CASE("Clouds cover the share of the sky that was asked for", "[clouds]") {
    const auto map = rendering::cloud_map(128);
    REQUIRE(map.size() == 128U * 128U);
    for (const double cover : {0.1, 0.44, 0.75}) {
        const auto covered = std::ranges::count_if(
            map, [cover](const glm::u8vec4& point) { return point.r / 255.0 > 1.0 - cover; });
        // Values are rounded to 1/255, which moves the edge by half a step.
        CHECK_THAT(static_cast<double>(covered) / static_cast<double>(map.size()),
                   WithinAbs(cover, 0.5 / 255.0 + 1e-3));
    }
}

TEST_CASE("The pattern of the clouds is always the same and joins at its edges", "[clouds]") {
    constexpr std::size_t kSize = 256;
    const auto map = rendering::cloud_map(kSize);
    CHECK(map == rendering::cloud_map(kSize));
    // Across the edge the pattern may not change more than it does between neighbours elsewhere.
    int inside = 0;
    int across = 0;
    for (std::size_t row = 0; row < kSize; ++row) {
        for (std::size_t column = 0; column + 1 < kSize; ++column) {
            inside =
                std::max(inside, std::abs(map[row * kSize + column].r - map[row * kSize + column + 1].r));
        }
        across = std::max(across, std::abs(map[row * kSize].r - map[row * kSize + kSize - 1].r));
    }
    CHECK(across <= inside);

    constexpr std::size_t kSide = 32;
    const auto cube = rendering::cloud_billows(kSide);
    REQUIRE(cube.size() == kSide * kSide * kSide);
    CHECK(cube == rendering::cloud_billows(kSide));
    const auto [low, high] = std::ranges::minmax(cube, {}, &glm::u8vec2::x);
    CHECK(low.x == 0);
    CHECK(high.x == 255);
}

TEST_CASE("A ray meets the layer of clouds where geometry says", "[clouds]") {
    SECTION("Straight up from below") {
        const auto span = rendering::ray_through_layer(200.0, 1.0, kLayer);
        CHECK_THAT(span.from_m, WithinAbs(800.0, 1e-3));
        CHECK_THAT(span.to_m, WithinAbs(2800.0, 1e-3));
    }
    SECTION("Straight down from above") {
        const auto span = rendering::ray_through_layer(5000.0, -1.0, kLayer);
        CHECK_THAT(span.from_m, WithinAbs(2000.0, 1e-3));
        CHECK_THAT(span.to_m, WithinAbs(4000.0, 1e-3));
    }
    SECTION("From inside it begins at the eye") {
        const auto span = rendering::ray_through_layer(2000.0, 1.0, kLayer);
        CHECK(span.from_m == 0.0);
        CHECK_THAT(span.to_m, WithinAbs(1000.0, 1e-3));
    }
    SECTION("Level below the clouds it meets them where the Earth has curved away") {
        // Height grows by d^2 / 2R, with the mean radius of 6,371 km.
        const auto span = rendering::ray_through_layer(0.0, 0.0, kLayer);
        CHECK_THAT(span.from_m, WithinRel(std::sqrt(2.0 * 6.371e6 * 1000.0), 1e-3));
        CHECK_THAT(span.to_m, WithinRel(std::sqrt(2.0 * 6.371e6 * 3000.0), 1e-3));
    }
    SECTION("Above the clouds a level ray misses them") {
        const auto span = rendering::ray_through_layer(4000.0, 0.0, kLayer);
        CHECK(span.to_m < span.from_m);
    }
}

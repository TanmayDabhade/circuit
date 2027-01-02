#include "engine/rendering/sky.h"
#include "game/night_sky.h"
#include "world/moon_position.h"
#include "world/sun_position.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

using namespace circuit;
using namespace std::chrono_literals;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using std::chrono::sys_days;

namespace {

glm::dvec3 among_stars(double ascension_deg, double declination_deg) {
    const double a = glm::radians(ascension_deg);
    const double d = glm::radians(declination_deg);
    return {std::cos(d) * std::cos(a), std::cos(d) * std::sin(a), std::sin(d)};
}

double degrees_between(const glm::dvec3& a, const glm::dvec3& b) {
    return glm::degrees(std::acos(std::clamp(glm::dot(a, b), -1.0, 1.0)));
}

std::filesystem::path star_file() {
    return std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/sky/stars.txt";
}

} // namespace

TEST_CASE("The moon stands and shines as the ephemeris says", "[world][sky]") {
    struct Row {
        std::chrono::sys_seconds utc;
        double ascension_deg, declination_deg, lit_percent;
    };
    // Computed with PyEphem 4 from the Earth's centre, for the equinox of the date.
    const Row rows[] = {
        {sys_days(2026y / 12 / 22) + 7h, 62.414, 26.075, 95.127},
        {sys_days(2024y / 1 / 15) + 3h, 346.787, -8.807, 17.967},
        {sys_days(2030y / 6 / 1) + 12h, 72.192, 22.678, 0.050},
        {sys_days(2010y / 9 / 9) + 22h, 185.520, -7.880, 3.541},
        {sys_days(2026y / 12 / 30), 177.509, -2.331, 58.483},
    };
    for (const Row& row : rows) {
        CAPTURE(row.ascension_deg);
        const glm::dvec3 moon = world::ecef_direction_to_moon(row.utc);
        const glm::dvec3 expected =
            world::ecef_from_stars(row.utc) * among_stars(row.ascension_deg, row.declination_deg);
        CHECK_THAT(glm::length(moon), WithinAbs(1.0, 1e-12));
        // The Almanac promises 0.3 degrees in longitude and 0.2 in latitude.
        CHECK(degrees_between(moon, expected) < 0.36);
        // At the quarters half a degree changes the lit share by 0.5 percent of the disc.
        const double lit = 50.0 * (1.0 - glm::dot(moon, world::ecef_direction_to_sun(row.utc)));
        CHECK_THAT(lit, WithinAbs(row.lit_percent, 0.5));
    }
}

TEST_CASE("The full moon gives a quarter of a lux, and a half moon a tenth of that", "[world][sky]") {
    const glm::dvec3 sun(1.0, 0.0, 0.0);
    // Magnitude -12.73 for the full moon; magnitude 0 is 2.1e-6 lux.
    CHECK_THAT(world::moon_illuminance_lux(sun, -sun), WithinRel(0.26, 0.05));
    const double half = world::moon_illuminance_lux(sun, {0.0, 1.0, 0.0});
    CHECK_THAT(half / world::moon_illuminance_lux(sun, -sun),
               WithinRel(0.09, 0.1)); // Allen: 2.60 magnitudes.
}

TEST_CASE("The stars are where they belong", "[sky]") {
    const auto stars = game::load_stars(star_file());
    REQUIRE(stars);
    CHECK(stars.value().size() > 1500); // The Bright Star Catalogue has about 1,600 to magnitude 5.0.
    const auto star_near = [&](double ascension_deg, double declination_deg, double magnitude) {
        // The sky turned: a catalogue for 2000 gives the same directions as the file.
        const glm::dvec3 there = among_stars(ascension_deg, declination_deg);
        return std::ranges::any_of(stars.value(), [&](const game::Star& star) {
            return degrees_between(star.direction, there) < 0.05 &&
                   std::abs(star.magnitude - magnitude) < 0.15;
        });
    };
    CHECK(star_near(101.287, -16.716, -1.46)); // Sirius.
    CHECK(star_near(279.234, 38.784, 0.03));   // Vega.
    CHECK(star_near(37.955, 89.264, 1.98));    // Polaris.
    CHECK(star_near(186.650, -63.099, 0.76));  // Acrux.

    // The pole star stands as high as the place is north, all night.
    const glm::dvec3 polaris =
        world::ecef_from_stars(sys_days(2026y / 12 / 22) + 9h) * among_stars(37.955, 89.264);
    CHECK_THAT(glm::degrees(std::asin(polaris.z)), WithinAbs(90.0, 0.8));
}

TEST_CASE("Stars come out after sunset, and the moon shows when it is up", "[sky]") {
    const auto stars = game::load_stars(star_file());
    REQUIRE(stars);
    const auto corners = [&](double sun_up, double moon_up) {
        game::SkyView view;
        view.to_sun = glm::normalize(glm::dvec3(1.0, sun_up, 0.0));
        view.to_moon = glm::normalize(glm::dvec3(-1.0, moon_up, 0.2));
        return game::night_sky_mesh(stars.value(), view);
    };
    CHECK(corners(0.5, -0.5).indices.empty());
    CHECK(corners(0.5, 0.5).vertices.size() == 4); // The moon by day.
    const auto night = corners(-0.5, -0.5);
    // About half of them are above the horizon.
    CHECK(night.vertices.size() / 4 > stars.value().size() / 3);
    CHECK(night.vertices.size() / 4 < stars.value().size() * 2 / 3);
    CHECK(corners(-0.5, 0.5).vertices.size() == night.vertices.size() + 4);
    for (const rendering::EffectVertex& vertex : night.vertices) {
        REQUIRE(vertex.a.y > 0.0F);
    }

    CHECK_FALSE(game::load_stars(star_file().parent_path() / "none.txt"));
}

TEST_CASE("Moonlight takes over at night and makes it brighter", "[sky]") {
    const glm::vec3 up = glm::normalize(glm::vec3(0.3F, 0.9F, 0.0F));
    const glm::vec3 below = glm::normalize(glm::vec3(-0.5F, -0.8F, 0.0F));
    const rendering::Moonlight moon{up, 0.2F};
    const rendering::MoonlitSky dark(below, {});
    const rendering::MoonlitSky lit(below, moon);
    CHECK(lit.to_light() == up);
    // Air takes about a tenth to a fifth of the green light from high above.
    CHECK(lit.direct_illuminance().y > 0.14F);
    CHECK(lit.direct_illuminance().y < 0.2F);
    CHECK(lit.ground_illuminance().y > 100.0F * dark.ground_illuminance().y);
    // As by day the moonlit sky is blue.
    const glm::vec3 sky = lit.luminance(glm::normalize(glm::vec3(-1.0F, 1.0F, 0.0F)));
    CHECK(sky.z > 1.5F * sky.x);

    // By day it changes nothing.
    const rendering::MoonlitSky day(up, {glm::normalize(glm::vec3(-0.5F, 0.5F, 0.0F)), 0.2F});
    CHECK(day.to_light() == up);
    CHECK(day.ground_illuminance() == rendering::SkyModel(up).ground_illuminance());
}

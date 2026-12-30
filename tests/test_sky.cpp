#include "engine/rendering/sky.h"
#include "simulation/geodesy.h"
#include "world/sun_position.h"

#include <catch_amalgamated.hpp>
#include <chrono>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

using namespace circuit;
using namespace std::chrono_literals;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

glm::vec3 sun_at(float elevation_deg) {
    const float elevation = glm::radians(elevation_deg);
    return {std::cos(elevation), std::sin(elevation), 0.0F};
}

} // namespace

TEST_CASE("The sun stands where the ephemeris puts it", "[world][sun]") {
    struct Row {
        const char* place;
        double latitude_deg, longitude_deg;
        std::chrono::sys_seconds utc;
        double azimuth_deg, elevation_deg;
    };
    using std::chrono::sys_days;
    // Computed with Skyfield 1.55 from the JPL ephemeris DE421, without refraction.
    const Row rows[] = {
        {"Honolulu", 21.31, -157.86, sys_days(2026y / 12 / 21) + 22h + 30min, 180.091, 45.251},
        {"Circuit's airfield", 0.0, -150.0, sys_days(2026y / 12 / 22) + 1h + 10min, 239.710, 37.944},
        {"London", 51.48, 0.0, sys_days(2026y / 6 / 21) + 12h, 179.114, 61.955},
        {"Sydney", -33.87, 151.21, sys_days(2026y / 3 / 20) + 21h, 81.783, 11.838},
        {"Quito", -0.18, -78.47, sys_days(2025y / 9 / 22) + 17h, 82.874, 88.377},
        {"Tromso at midnight", 69.65, 18.96, sys_days(2027y / 6 / 21) + 23h, 3.210, 3.118},
        {"New York", 40.71, -74.01, sys_days(2024y / 2 / 29) + 15h + 45min, 153.401, 38.002},
        {"Cape Town", -33.92, 18.42, sys_days(2030y / 11 / 5) + 6h + 20min, 88.408, 31.344},
        {"Tokyo", 35.68, 139.69, sys_days(2020y / 1 / 1) + 3h, 184.197, 31.153},
        {"Longyearbyen in the polar night", 78.22, 15.65, sys_days(2035y / 12 / 1) + 11h, 183.228, -10.044},
    };
    for (const Row& row : rows) {
        CAPTURE(row.place);
        const simulation::LocalFrame frame(
            {glm::radians(row.latitude_deg), glm::radians(row.longitude_deg), 0.0});
        const glm::dvec3 sun = frame.vector_to_local(world::ecef_direction_to_sun(row.utc));
        const double azimuth = glm::radians(row.azimuth_deg);
        const double elevation = glm::radians(row.elevation_deg);
        const glm::dvec3 expected(std::sin(azimuth) * std::cos(elevation), std::sin(elevation),
                                  -std::cos(azimuth) * std::cos(elevation));
        CHECK_THAT(glm::length(sun), WithinAbs(1.0, 1e-12));
        // A3 allows 0.5 degrees; the formulae promise 0.01, and clock differences and parallax add as much.
        CHECK(glm::degrees(std::acos(std::min(glm::dot(sun, expected), 1.0))) < 0.03);
    }
}

TEST_CASE("The sky model gives plausible daylight", "[sky]") {
    const glm::vec3 to_sun = glm::normalize(glm::vec3(0.5F, 0.8F, 0.3F));
    const rendering::SkyModel sky(to_sun);
    const glm::vec3 zenith = sky.luminance({0.0F, 1.0F, 0.0F});
    CHECK(zenith.z > 2.0F * zenith.x); // Blue.
    CHECK(zenith.y > 500.0F);          // Clear zeniths measure roughly 1,000 to 10,000 cd/m2.
    CHECK(zenith.y < 10'000.0F);
    const glm::vec3 sun = sky.sun_illuminance();
    CHECK(sun.y > 80'000.0F);
    CHECK(sun.y < 120'000.0F);
    CHECK(sun.x > sun.z); // Air removes blue from the direct beam.
    const glm::vec3 horizon = sky.luminance(glm::normalize(glm::vec3(-0.5F, 0.02F, -0.3F)));
    CHECK(horizon.y > zenith.y);
}

TEST_CASE("Twilight fades as published, by a factor of a million in 18 degrees", "[sky]") {
    // Light on level ground under a clear sky, from the Explanatory Supplement to the Astronomical Almanac
    // (Seidelmann, 1992), as commonly quoted. Real skies differ by tens of percent and the model leaves out
    // light scattered more than twice, so within a factor of two.
    for (const auto& [elevation_deg, published_lux] :
         {std::pair{-0.8F, 453.0F}, std::pair{-6.0F, 3.40F}, std::pair{-12.0F, 8.31e-3F},
          std::pair{-18.0F, 6.51e-4F}}) {
        CAPTURE(elevation_deg);
        const rendering::SkyModel sky(sun_at(elevation_deg));
        CHECK(glm::length(sky.sun_illuminance()) == 0.0F);
        const float light = sky.ground_illuminance().y;
        CHECK(light > published_lux / 2.0F);
        CHECK(light < published_lux * 2.0F);
    }
}

TEST_CASE("Sunset is red in the west, and the shadow of the Earth rises in the east", "[sky]") {
    const rendering::SkyModel sky(sun_at(-3.0F));
    const glm::vec3 west = sky.luminance(glm::normalize(glm::vec3(1.0F, 0.02F, 0.0F)));
    const glm::vec3 east = sky.luminance(glm::normalize(glm::vec3(-1.0F, 0.02F, 0.0F)));
    CHECK(west.x > 3.0F * west.z);
    CHECK(west.y > 5.0F * east.y);
}

TEST_CASE("The night sky keeps a glow, and nothing is negative or infinite", "[sky]") {
    for (const float elevation_deg : {-90.0F, -21.0F, -0.01F, 0.0F, 0.01F, 90.0F}) {
        CAPTURE(elevation_deg);
        const rendering::SkyModel sky(glm::normalize(sun_at(elevation_deg)));
        for (const glm::vec3 direction :
             {glm::vec3(0.0F, 1.0F, 0.0F), glm::vec3(1.0F, 0.0F, 0.0F), glm::vec3(0.0F, -1.0F, 0.0F)}) {
            const glm::vec3 value = sky.luminance(direction);
            for (int channel = 0; channel < 3; ++channel) {
                CHECK(value[channel] > 0.0F);
                CHECK(value[channel] < 1e6F);
            }
        }
    }
}

TEST_CASE("Exposure leaves daylight alone and never makes a darker scene brighter", "[sky]") {
    CHECK(rendering::exposure_gain(120'000.0F) == 1.0F);
    CHECK(rendering::exposure_gain(50'000.0F) == 1.0F);
    float previous = 50'000.0F;
    for (float light = 50'000.0F; light > 1e-4F; light /= 2.0F) {
        const float shown = light * rendering::exposure_gain(light);
        CHECK(shown <= previous);
        previous = shown;
    }
    // At 10,000 times less light, 10,000^0.18 = 5.248 times darker.
    CHECK_THAT(5.0F * rendering::exposure_gain(5.0F), WithinRel(50'000.0F / 5.248F, 1e-3F));
    CHECK(std::isfinite(rendering::exposure_gain(0.0F)));
}

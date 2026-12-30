#include "simulation/standard_atmosphere.h"

#include <catch_amalgamated.hpp>

using Catch::Matchers::WithinRel;
using circuit::simulation::standard_atmosphere;

TEST_CASE("Dry ISA matches standard atmosphere tables through 20 km", "[simulation][isa]") {
    // ISO 2533 standard atmosphere at geopotential heights. D2 allows 0.1% including table rounding.
    struct Row {
        double height_m, temperature_k, pressure_pa, density_kg_m3, sound_m_s;
    };
    constexpr Row kRows[] = {{0, 288.15, 101325, 1.225, 340.294},
                             {5000, 255.65, 54019.9, 0.736116, 320.529},
                             {11000, 216.65, 22632.1, 0.363918, 295.069},
                             {15000, 216.65, 12044.6, 0.193674, 295.069},
                             {20000, 216.65, 5474.89, 0.088035, 295.069}};
    for (const auto& row : kRows) {
        CAPTURE(row.height_m);
        const auto air = standard_atmosphere(row.height_m);
        CHECK_THAT(air.temperature_k, WithinRel(row.temperature_k, 0.001));
        CHECK_THAT(air.static_pressure_pa, WithinRel(row.pressure_pa, 0.001));
        CHECK_THAT(air.air_density_kg_m3, WithinRel(row.density_kg_m3, 0.001));
        CHECK_THAT(air.speed_of_sound_m_s, WithinRel(row.sound_m_s, 0.001));
        CHECK(air.wind_ecef_m_s == glm::dvec3(0.0));
    }
}

TEST_CASE("ISA pressure decreases across the tropopause and bounds the supported column",
          "[simulation][isa]") {
    CHECK(standard_atmosphere(-50).static_pressure_pa == standard_atmosphere(0).static_pressure_pa);
    CHECK(standard_atmosphere(21000).static_pressure_pa == standard_atmosphere(20000).static_pressure_pa);
    double previous_pa = standard_atmosphere(0).static_pressure_pa;
    for (int h = 1; h <= 20000; ++h) {
        const auto pressure_pa = standard_atmosphere(h).static_pressure_pa;
        REQUIRE(pressure_pa < previous_pa);
        previous_pa = pressure_pa;
    }
}

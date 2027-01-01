#include "world/airport_lights.h"

#include "world/approach_guidance.h"
#include "world/field_frame.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <vector>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using world::AirportLight;
using Beam = AirportLight::Beam;
using Color = AirportLight::Color;

namespace {

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction loaded =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    return loaded;
}

/// Lights a pilot moving along (+1) or against (-1) the runway's heading sees.
std::vector<AirportLight> seen_by(const std::vector<AirportLight>& lights, double direction) {
    std::vector<AirportLight> seen;
    std::ranges::copy_if(lights, std::back_inserter(seen), [&](const AirportLight& light) {
        return std::abs(light.position_m.x) < 100.0 && light.beam == Beam::kOneWay &&
               light.axis.z * direction > 0.99;
    });
    return seen;
}

} // namespace

TEST_CASE("Runway lights tell each pilot how much runway is left", "[world][lights]") {
    for (const world::Airfield& airfield : terrain().airfields()) {
        CAPTURE(airfield.ident);
        const double half_length = airfield.length_m / 2.0;
        const double half_width = airfield.runway_width_m() / 2.0;
        const auto lights = world::airport_lights(airfield);
        for (const double direction : {1.0, -1.0}) {
            CAPTURE(direction);
            std::vector<double> right_edge;
            std::vector<double> centre;
            int green = 0;
            int end_red = 0;
            for (const AirportLight& light : seen_by(lights, direction)) {
                const double left_m = half_length + direction * light.position_m.z;
                const double right_m = direction * light.position_m.x;
                if (left_m < -10.0) {
                    FAIL_CHECK("A light behind the end shines at whoever takes off");
                }
                if (left_m > airfield.length_m + 10.0) {
                    CHECK(light.color == Color::kWhite); // Approach lights.
                } else if (left_m > airfield.length_m) {
                    CHECK(light.color == Color::kGreen);
                    ++green;
                } else if (left_m < 0.0) {
                    CHECK(light.color == Color::kRed);
                    ++end_red;
                } else if (std::abs(right_m) < 0.1) {
                    centre.push_back(left_m);
                    if (left_m < 299.0) {
                        CHECK(light.color == Color::kRed);
                    } else if (left_m > 901.0) {
                        CHECK(light.color == Color::kWhite);
                    }
                } else {
                    // Beside the runway, not on it, and within 3 m.
                    CHECK(std::abs(right_m) > half_width);
                    CHECK(std::abs(right_m) < half_width + 3.0);
                    const bool caution = left_m < std::min(600.0, airfield.length_m / 3.0);
                    CHECK(light.color == (caution ? Color::kYellow : Color::kWhite));
                    if (right_m > 0.0) {
                        right_edge.push_back(left_m);
                    }
                }
            }
            CHECK(green >= 6);
            CHECK(end_red >= 6);
            std::ranges::sort(right_edge);
            CHECK_THAT(right_edge.front(), WithinAbs(0.0, 1e-6));
            CHECK_THAT(right_edge.back(), WithinAbs(airfield.length_m, 1e-6));
            for (std::size_t i = 1; i < right_edge.size(); ++i) {
                CHECK(right_edge[i] - right_edge[i - 1] <= 60.0 + 1e-6);
            }
            CHECK(centre.empty() == (airfield.length_m <= 2000.0));
        }
    }
}

TEST_CASE("Lights lead to each threshold on the runway's line", "[world][lights]") {
    for (const world::Airfield& airfield : terrain().airfields()) {
        CAPTURE(airfield.ident);
        for (const double direction : {1.0, -1.0}) {
            std::vector<double> before;
            double bar_m = 0.0;
            for (const AirportLight& light : seen_by(world::airport_lights(airfield), direction)) {
                const double before_m = direction * light.position_m.z - airfield.length_m / 2.0;
                if (before_m < 10.0) {
                    continue;
                }
                before.push_back(before_m);
                bar_m = std::max(bar_m, std::abs(light.position_m.x));
            }
            REQUIRE_FALSE(before.empty());
            std::ranges::sort(before);
            const bool precision = airfield.length_m > 2000.0;
            CHECK_THAT(before.back(), WithinAbs(precision ? 900.0 : 420.0, 1e-6));
            double last = 0.0;
            for (const double place : before) {
                CHECK(place - last <= (precision ? 30.0 : 60.0) + 1e-6);
                last = place;
            }
            CHECK_THAT(bar_m, WithinAbs(15.0, 1e-6)); // The bar at 300 m is 30 m wide.
        }
    }
}

TEST_CASE("The runway's edges can be seen from the side", "[world][lights]") {
    for (const world::Airfield& airfield : terrain().airfields()) {
        const auto count =
            std::ranges::count_if(world::airport_lights(airfield), [&](const AirportLight& light) {
                return light.beam == Beam::kAllRound && light.color == Color::kWhite;
            });
        CHECK(static_cast<double>(count) >= 2.0 * airfield.length_m / 60.0);
    }
}

TEST_CASE("Red and white alternate on the centreline 900 m before the end", "[world][lights]") {
    const auto& all = terrain().airfields();
    const auto longest = std::ranges::max_element(all, {}, &world::Airfield::length_m);
    REQUIRE(longest->length_m > 2000.0);
    for (const double direction : {1.0, -1.0}) {
        std::vector<std::pair<double, Color>> zone;
        for (const AirportLight& light : seen_by(world::airport_lights(*longest), direction)) {
            const double left_m = longest->length_m / 2.0 + direction * light.position_m.z;
            if (std::abs(light.position_m.x) < 0.1 && left_m > 301.0 && left_m < 899.0) {
                zone.emplace_back(left_m, light.color);
            }
        }
        std::ranges::sort(zone);
        // Both ends of the runway have a red or green light at x = 0 as well, but not in this zone.
        REQUIRE(zone.size() >= 18);
        for (std::size_t i = 1; i < zone.size(); ++i) {
            CHECK(zone[i].second != zone[i - 1].second);
        }
    }
}

TEST_CASE("Blue lights stand beside the taxiways, never on pavement", "[world][lights]") {
    for (const world::Airfield& airfield : terrain().airfields()) {
        CAPTURE(airfield.ident);
        const world::AirportLayout layout = world::airport_layout(airfield);
        int count = 0;
        for (const AirportLight& light : world::airport_lights(airfield)) {
            if (light.color != Color::kBlue) {
                continue;
            }
            ++count;
            const world::FieldPositionM place(light.position_m.x, -light.position_m.z);
            CHECK(layout.surface_at(place) == simulation::SurfaceKind::kTerrain);
            CHECK(light.beam == Beam::kAllRound);
            const bool beside = std::ranges::any_of(layout.pavements, [&](const world::Pavement& pavement) {
                return pavement.kind != world::Pavement::Kind::kRunway &&
                       glm::distance(place, glm::clamp(place, pavement.from_m, pavement.to_m)) < 3.0;
            });
            CHECK(beside);
        }
        CHECK(count > 40);
    }
}

TEST_CASE("The drawn PAPI changes where the guidance says", "[world][lights]") {
    const world::Airfield& airfield = terrain().airfields().front();
    const world::FieldFrame field(world::geodetic_from_map(airfield.centre_km, airfield.elevation_m),
                                  airfield.heading_rad);
    std::vector<AirportLight> papi;
    std::ranges::copy_if(world::airport_lights(airfield), std::back_inserter(papi),
                         [](const AirportLight& light) { return light.beam == Beam::kApproachSlope; });
    REQUIRE(papi.size() == 8);
    for (const double direction : {1.0, -1.0}) {
        const std::size_t first = direction > 0.0 ? 0 : 4;
        for (const double angle_deg : {2.2, 2.6, 2.9, 3.0, 3.1, 3.3, 3.8}) {
            CAPTURE(direction, angle_deg);
            // 5 km before the aim point, 300 m past the threshold.
            const double before_m = airfield.length_m / 2.0 - 300.0 + 5000.0;
            const glm::dvec3 eye(0.0, 5000.0 * std::tan(glm::radians(angle_deg)), direction * before_m);
            int white = 0;
            for (std::size_t i = first; i < first + 4; ++i) {
                // As in shaders/light.mat.
                const glm::dvec3 to_eye = glm::normalize(eye - papi[i].position_m);
                white += glm::dot(to_eye, papi[i].axis) > 0.0 ? 1 : 0;
                CHECK(papi[i].axis.z * direction <
                      0.0); // Leans away from the approach, so the front is right.
                // On the pilot's left.
                CHECK(papi[i].position_m.x * direction < -airfield.runway_width_m() / 2.0);
            }
            const int expected = angle_deg < 2.5    ? 0
                                 : angle_deg < 2.83 ? 1
                                 : angle_deg < 3.17 ? 2
                                 : angle_deg < 3.5  ? 3
                                                    : 4;
            CHECK(white == expected);
        }
    }
}

TEST_CASE("The mesh of the lights carries what the shader needs", "[world][lights]") {
    const world::Airfield& airfield = terrain().airfields().front();
    const auto lights = world::airport_lights(airfield);
    const auto placed = world::light_mesh(airfield, lights);
    REQUIRE(placed.mesh.positions.size() == 4 * lights.size());
    REQUIRE(placed.mesh.indices.size() == 6 * lights.size());
    const world::FieldFrame field(world::geodetic_from_map(airfield.centre_km, airfield.elevation_m),
                                  airfield.heading_rad);
    for (std::size_t i = 0; i < lights.size(); ++i) {
        glm::dvec3 middle(0.0);
        for (std::size_t k = 4 * i; k < 4 * i + 4; ++k) {
            middle += glm::dvec3(placed.mesh.positions[k]) / 4.0;
            CHECK_THAT(std::abs(placed.mesh.uvs[k].x), WithinAbs(lights[i].intensity_cd, 1e-3));
            CHECK(std::lround(std::abs(placed.mesh.uvs[k].y)) == 1 + static_cast<int>(lights[i].beam));
            CHECK(glm::distance(glm::dvec3(placed.mesh.normals[k]), field.vector_to_ecef(lights[i].axis)) <
                  1e-6);
        }
        const auto place = simulation::geodetic_from_ecef(placed.centre_ecef_m + middle);
        // The Earth's curve must not bury the inset lights or lift the two service masts.
        CHECK(place.height_m > airfield.elevation_m);
        if (std::abs(lights[i].position_m.x) == 324.0 && lights[i].color == Color::kWhite) {
            CHECK_THAT(place.height_m, WithinAbs(airfield.elevation_m + 10., .001));
        } else {
            CHECK(place.height_m < airfield.elevation_m + 0.6);
        }
    }
}

TEST_CASE("Each parallel runway has its own edge, threshold and centre lights", "[world][lights]") {
    for (const auto& field : terrain().airfields()) {
        CAPTURE(field.ident);
        const auto lights = world::airport_lights(field);
        const auto layout = world::airport_layout(field);
        int taxi = 0;
        for (const auto& light : lights) {
            if (light.color == Color::kGreen && light.beam == Beam::kAllRound) {
                ++taxi;
                CHECK(layout.surface_at({light.position_m.x, -light.position_m.z}) ==
                      simulation::SurfaceKind::kTaxiway);
            }
        }
        CHECK(taxi >= field.length_m / 30 - 1);
        const double offset = world::parallel_runway_m(field);
        CHECK(std::ranges::count(layout.pavements, world::Pavement::Kind::kRunway, &world::Pavement::kind) ==
              (field.length_m >= 2400 ? 2 : 1));
        if (offset == 0)
            continue;
        const auto half = field.length_m / 2;
        CHECK(layout.surface_at({offset, 0}) == simulation::SurfaceKind::kRunway);
        for (double sign : {-1., 1.})
            CHECK(layout.surface_at({offset / 2, sign * (half - 30)}) == simulation::SurfaceKind::kTaxiway);
        int matched = 0;
        for (const auto& light : lights) {
            if (std::abs(light.position_m.x) > 30 || std::abs(light.position_m.z) > half + 5 ||
                light.beam == Beam::kApproachSlope)
                continue;
            if (std::ranges::any_of(lights, [&](const AirportLight& other) {
                    return other.color == light.color && other.beam == light.beam &&
                           other.axis == light.axis &&
                           other.position_m == light.position_m + glm::dvec3(offset, 0, 0);
                }))
                ++matched;
            else
                FAIL("Missing parallel runway lamp");
        }
        CHECK(matched > 100);
    }
}

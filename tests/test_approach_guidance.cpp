#include "world/approach_guidance.h"

#include <catch_amalgamated.hpp>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using world::ApproachGuidance;

namespace {

constexpr simulation::GeodeticPosition kThreshold{0.02, -2.6, 45.0};
constexpr double kHeadingRad = glm::radians(70.0);

/// A place seen from a point on the ground at an angle, against the direction of landing.
glm::dvec3 seen_from(const glm::dvec3& origin_ecef_m, double distance_m, double angle_deg) {
    const simulation::LocalFrame frame(simulation::geodetic_from_ecef(origin_ecef_m));
    const double angle = glm::radians(angle_deg);
    return frame.position_to_ecef(distance_m * glm::dvec3(-std::sin(kHeadingRad) * std::cos(angle),
                                                          std::sin(angle),
                                                          std::cos(kHeadingRad) * std::cos(angle)));
}

/// The angle at which a light is half white, found without knowing its setting.
double changeover_deg(const ApproachGuidance& guidance, std::size_t light, double distance_m, double level) {
    double low = 1.0;
    double high = 6.0;
    for (int i = 0; i < 60; ++i) {
        const double middle = (low + high) / 2.0;
        const auto seen = guidance.whiteness(seen_from(guidance.lights_ecef_m()[light], distance_m, middle));
        (seen[light] < level ? low : high) = middle;
    }
    return (low + high) / 2.0;
}

} // namespace

TEST_CASE("The approach lights change at the published angles", "[world][approach]") {
    const ApproachGuidance guidance(kThreshold, kHeadingRad, 45.0);
    const double published_deg[] = {2.5, 2.8333, 3.1667, 3.5};
    for (const double distance_m : {500.0, 5'000.0, 14'000.0}) {
        for (std::size_t light = 0; light < 4; ++light) {
            CAPTURE(distance_m, light);
            // Backlog task A4 allows 0.05 degrees, for the whole change from red to white.
            CHECK_THAT(changeover_deg(guidance, light, distance_m, 0.001),
                       WithinAbs(published_deg[light], 0.05));
            CHECK_THAT(changeover_deg(guidance, light, distance_m, 0.5),
                       WithinAbs(published_deg[light], 0.001));
            CHECK_THAT(changeover_deg(guidance, light, distance_m, 0.999),
                       WithinAbs(published_deg[light], 0.05));
        }
    }
}

TEST_CASE("The number of white lights tells high from low", "[world][approach]") {
    const ApproachGuidance guidance(kThreshold, kHeadingRad, 45.0);
    const glm::dvec3 middle = (guidance.lights_ecef_m()[0] + guidance.lights_ecef_m()[3]) / 2.0;
    using Lights = std::array<double, 4>;
    const auto at = [&](double angle_deg) {
        return guidance.whiteness(seen_from(middle, 6'000.0, angle_deg));
    };
    CHECK(at(2.2) == Lights{0, 0, 0, 0});
    CHECK(at(2.67) == Lights{1, 0, 0, 0});
    CHECK(at(3.0) == Lights{1, 1, 0, 0}); // Red next to the runway.
    CHECK(at(3.33) == Lights{1, 1, 1, 0});
    CHECK(at(4.0) == Lights{1, 1, 1, 1});
}

TEST_CASE("The lights stand left of the runway beside the aim point", "[world][approach]") {
    const ApproachGuidance guidance(kThreshold, kHeadingRad, 45.0);
    const double right_m[] = {-64.5, -55.5, -46.5, -37.5};
    for (std::size_t light = 0; light < 4; ++light) {
        const auto place = guidance.position(guidance.lights_ecef_m()[light]);
        CHECK_THAT(place.right_m, WithinAbs(right_m[light], 1e-6));
        CHECK_THAT(place.to_threshold_m, WithinAbs(-300.0, 1e-6));
        CHECK_THAT(place.above_threshold_m, WithinAbs(0.0, 1e-6));
    }
}

TEST_CASE("The approach position is measured from the threshold", "[world][approach]") {
    const ApproachGuidance guidance(kThreshold, kHeadingRad, 45.0);
    const auto threshold = guidance.position(simulation::ecef_from_geodetic(kThreshold));
    // The Earth curves away by 300^2 / 2R = 7 mm over the 300 m to the aim point.
    CHECK_THAT(threshold.to_threshold_m, WithinAbs(0.0, 0.01));
    CHECK_THAT(threshold.right_m, WithinAbs(0.0, 0.01));
    CHECK_THAT(threshold.above_threshold_m, WithinAbs(0.0, 0.01));

    // 1,000 m before the threshold, 30 m right of the centreline, on the path: 1,300 m * tan 3 deg = 68.13 m.
    const simulation::LocalFrame frame(kThreshold);
    const glm::dvec3 back(-std::sin(kHeadingRad), 0.0, std::cos(kHeadingRad));
    const glm::dvec3 right(std::cos(kHeadingRad), 0.0, std::sin(kHeadingRad));
    const auto place =
        guidance.position(frame.position_to_ecef(back * 1000.0 + right * 30.0 + glm::dvec3(0.0, 68.13, 0.0)));
    CHECK_THAT(place.to_threshold_m, WithinAbs(1000.0, 0.02));
    CHECK_THAT(place.right_m, WithinAbs(30.0, 0.02));
    CHECK_THAT(glm::degrees(place.glide_path_error_rad), WithinAbs(0.0, 0.005));
}

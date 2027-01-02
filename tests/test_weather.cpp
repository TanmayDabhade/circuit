#include "game/circuit_guide.h"
#include "game/cloud_cover.h"
#include "game/rain.h"
#include "game/weather.h"
#include "simulation/geodesy.h"
#include "simulation/simulation_clock.h"

#include <array>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>

using namespace circuit;
using Catch::Approx;
using game::WindStrength;

TEST_CASE("Wind blows from where it is said to, and stronger higher up", "[weather]") {
    const game::Wind west(WindStrength::kModerate, glm::radians(270.0));
    const glm::dvec3 low = west.mean_m_s(10.0);
    CHECK(low.x == Approx(15.0 * 1852.0 / 3600.0)); // 15 knots to the east, by definition of the knot.
    CHECK(std::abs(low.z) < 1e-9);
    CHECK(low.y == 0.0);
    // The power law: (100 / 10)^(1/7) = 1.3895.
    CHECK(west.mean_m_s(100.0).x == Approx(1.3895 * low.x).epsilon(1e-4));
    CHECK(west.mean_m_s(5000.0).x == west.mean_m_s(600.0).x);
    CHECK(west.report() == "Wind 270 at 15");
    CHECK(game::Wind(WindStrength::kStrong, glm::radians(-2.0)).report() == "Wind 360 at 25");
    CHECK(game::Wind().report() == "Wind calm");
    CHECK(game::Wind().step(100.0, 100.0) == glm::dvec3(0.0));
}

TEST_CASE("Gusts are as strong and as long as the Dryden model says", "[weather]") {
    // At 1000 ft the shape is 0.177 + 0.823 = 1, so that all three are equal: a tenth of the wind, and 1000
    // ft.
    const game::Turbulence high = game::turbulence(10.0, 304.8);
    CHECK(high.up_m_s == Approx(1.0));
    CHECK(high.level_m_s == Approx(1.0));
    CHECK(high.up_scale_m == Approx(304.8));
    CHECK(high.level_scale_m == Approx(304.8));
    CHECK(game::turbulence(10.0, 4000.0).level_m_s == 0.0);
    CHECK(game::turbulence(10.0, 0.0).up_m_s == 0.0); // The ground is in the way.

    constexpr double kHeightM = 304.8;
    constexpr double kSpeedM_s = 200.0;
    game::Wind wind(WindStrength::kStrong, 0.0);
    const glm::dvec3 mean = wind.mean_m_s(kHeightM);
    const double expected = game::turbulence(game::speed_m_s(WindStrength::kStrong), kHeightM).up_m_s;
    constexpr int kSteps = 600'000;
    // After one length of the scale, what is left of a gust is 1 / e of it.
    constexpr int kLater = 91; // 304.8 m at 200 m/s and 60 steps per second.
    std::array<glm::dvec3, kLater> earlier{};
    glm::dvec3 squares(0.0);
    glm::dvec3 products(0.0);
    for (int i = 0; i < kSteps; ++i) {
        const glm::dvec3 gust = wind.step(kHeightM, kSpeedM_s) - mean;
        auto& before = earlier.at(static_cast<std::size_t>(i % kLater));
        squares += gust * gust;
        products += gust * before;
        before = gust;
    }
    // 10,000 s hold about 3300 independent gusts, so the variance is known to 2.5% and its root to half of
    // it. Four times that is allowed, and as much for the correlation.
    for (int axis = 0; axis < 3; ++axis) {
        CHECK(std::sqrt(squares[axis] / kSteps) == Approx(expected).epsilon(0.05));
        CHECK(products[axis] / squares[axis] == Approx(std::exp(-1.0)).margin(0.07));
    }
}

TEST_CASE("The same flight meets the same gusts", "[weather]") {
    game::Wind one(WindStrength::kModerate, 1.0, 1.5);
    game::Wind other = one;
    std::array<glm::dvec3, 200> first{};
    for (glm::dvec3& gust : first) {
        gust = one.step(500.0, 150.0);
        CHECK(other.step(500.0, 150.0) == gust);
    }
    one.restart();
    for (const glm::dvec3& gust : first) {
        CHECK(one.step(500.0, 150.0) == gust);
    }
}

TEST_CASE("The nose points into the wind so that the track is the course", "[weather]") {
    const glm::dvec2 wind_m_s(12.0, -5.0); // To the east, and from the north.
    constexpr double kAirspeedM_s = 90.0;
    for (const double degrees : {0.0, 45.0, 90.0, 200.0, 310.0}) {
        const double course = glm::radians(degrees);
        const double heading = game::heading_for_course(course, wind_m_s, kAirspeedM_s);
        const glm::dvec2 over_ground =
            kAirspeedM_s * glm::dvec2(std::sin(heading), std::cos(heading)) + wind_m_s;
        const double track = std::atan2(over_ground.x, over_ground.y);
        CHECK(std::abs(std::remainder(track - course, 2.0 * std::numbers::pi)) < 1e-9);
    }
}

TEST_CASE("The guide reckons with the wind in the air, on either side", "[weather][guide]") {
    for (const auto side : {game::CircuitSide::kLeft, game::CircuitSide::kRight}) {
        simulation::AircraftConfiguration aircraft;
        aircraft.response.approach_m_s = 70.0;
        game::CircuitGuide guide(aircraft, 2000.0, 0.0, 0.0, side);
        guide.join(game::CircuitGuide::Leg::kFinal);
        game::CircuitPosition now;
        now.field_m = {0.0, -4000.0};
        now.height_m = 200.0;
        now.speed_m_s = 70.0;
        now.on_ground = false;
        now.wind_m_s = {7.0, 0.0}; // To the right: the nose goes left, by asin(0.1).
        guide.update(now);
        CHECK(guide.target().heading_rad == Approx(2.0 * std::numbers::pi - std::asin(0.1)));
    }
}

TEST_CASE("Below closed clouds it is dark and hazy, above them as on a clear day", "[weather]") {
    for (const auto cover : {game::CloudCover::kOvercast, game::CloudCover::kRain}) {
        const auto layer = game::cloud_layer(cover);
        CHECK(layer.cover > 1.0);
        CHECK(game::gloom(cover, layer.base_m - 100.0).shade > 0.9);
        CHECK(game::gloom(cover, layer.base_m - 100.0).haze_per_m > 0.0);
        CHECK(game::gloom(cover, layer.top_m).shade == 0.0);
        CHECK(game::gloom(cover, layer.top_m).haze_per_m == 0.0);
    }
    CHECK(game::gloom(game::CloudCover::kRain, 300.0).rain == 1.0);
    CHECK(game::gloom(game::CloudCover::kOvercast, 300.0).rain == 0.0);
    CHECK(game::gloom(game::CloudCover::kBroken, 300.0).shade == 0.0);
}

TEST_CASE("Rain falls past a standing eye and comes from ahead in flight", "[weather]") {
    const simulation::GeodeticPosition place{0.5, 0.2, 500.0};
    const simulation::LocalFrame frame(place);
    const glm::dvec3 eye = simulation::ecef_from_geodetic(place);
    game::Rain rain(400);
    CHECK(rain.mesh(frame, 1.0, 0.5).indices.empty()); // Nobody looked yet.
    constexpr double kFrameS = 1.0 / 60.0;
    rain.update(kFrameS, eye, glm::dvec3(0.0));
    rain.update(kFrameS, eye, glm::dvec3(0.0));
    CHECK(rain.passing_m_s().y == Approx(-6.5)); // Gunn and Kinzer, 2 mm.
    CHECK(std::abs(rain.passing_m_s().x) < 1e-6);

    // 100 m/s north. Places on the Earth are known to a few nanometres, which a frame makes micrometres a
    // second.
    rain.update(kFrameS, eye + frame.vector_to_ecef({0.0, 0.0, -100.0 * kFrameS}), glm::dvec3(0.0));
    CHECK(rain.passing_m_s().z == Approx(100.0).epsilon(1e-4));

    const auto all = rain.mesh(frame, 1.0, 0.5);
    CHECK(all.indices.size() > 400); // Six for each drop that is not too far.
    CHECK(rain.mesh(frame, 0.5, 0.5).indices.size() < all.indices.size());
    CHECK(rain.mesh(frame, 0.0, 0.5).indices.empty());
    constexpr float kNearestM = 3.0F;
    const glm::vec3 at(frame.position_to_local(eye + frame.vector_to_ecef({0.0, 0.0, -100.0 * kFrameS})));
    for (const auto& corner : rain.mesh(frame, 1.0, kNearestM).vertices) {
        CHECK(glm::distance(corner.position_m, at) > kNearestM - 0.02F); // Less half of a streak's width.
    }
}

#include "simulation/simulation_clock.h"
#include "simulation/tire_forces.h"

#include <catch_amalgamated.hpp>
#include <cmath>
#include <glm/trigonometric.hpp>
#include <random>

namespace {
using namespace circuit::simulation;
const std::array<StrutInput, 3> kRig = {{{{0, 0, -3}}, {{-1, 0, 1}}, {{1, 0, 1}}}};
const std::array<WheelSupport, 3> kSupport = {{{0, 2500}, {0, 3750}, {0, 3750}}};
const TireParameters kPavement{1000, 3000, glm::radians(30.0), 0, 10, {0.7, 0.7, 0.7}};

TEST_CASE("Braking and steering share each wheel's friction circle", "[simulation][tires]") {
    std::mt19937 rng(357);
    std::uniform_real_distribution<double> unit(0, 1);
    for (int n = 0; n < 5000; ++n) {
        AircraftControls u;
        u.brake_left = unit(rng);
        u.brake_right = unit(rng);
        auto support = kSupport;
        for (auto& leg : support)
            leg.normal_n *= unit(rng);
        const TaxiMotion free{unit(rng) * 10 - 5, unit(rng) * 60 - 30, unit(rng) * 2 - 1};
        auto pavement = kPavement;
        pavement.nose_wheel_rad *= 2 * unit(rng) - 1;
        const auto result = resolve_tires(kRig, support, pavement, free, u, kStepSeconds);
        for (std::size_t i = 0; i < support.size(); ++i) {
            const auto& f = result.wheels[i];
            // Allow only rounding in the square root at kilonewton scale.
            REQUIRE(std::hypot(f.rolling_n, f.lateral_n) <= support[i].normal_n * kPavement.grip[i] + 1e-9);
        }
        const auto energy = [](TaxiMotion v) {
            return 0.5 * (1000 * (v.right_m_s * v.right_m_s + v.forward_m_s * v.forward_m_s) +
                          3000 * v.yaw_body_rad_s * v.yaw_body_rad_s);
        };
        REQUIRE(energy(result.motion) <= energy(free) + 1e-9);
    }
}

TEST_CASE("A full pedal at 50 knots leaves lateral slip at the nose", "[simulation][tires]") {
    const AircraftControls u;
    const double speed = 50 * 1852.0 / 3600;
    const auto result = resolve_tires(kRig, kSupport, kPavement, {0, speed, 0}, u, kStepSeconds);
    CHECK(result.motion.yaw_body_rad_s < 0);
    // Even all three tyres at maximum grip cannot cancel half the forward speed in one tick.
    CHECK(std::abs(result.wheels[0].slip_m_s) > 10);
    CHECK(std::abs(result.motion.yaw_body_rad_s) < 0.1);
    CHECK(result.motion.forward_m_s > speed - 0.2);
}
TEST_CASE("Differential brakes unload, turn in opposite directions and stop without reversing",
          "[simulation][tires]") {
    auto straight = kPavement;
    straight.nose_wheel_rad = 0;
    AircraftControls u;
    u.brake_left = 1;
    const auto left = resolve_tires(kRig, kSupport, straight, {0, 10, 0}, u, kStepSeconds);
    CHECK(left.motion.yaw_body_rad_s > 0);
    auto support = kSupport;
    support[1].normal_n = 0;
    const auto unloaded = resolve_tires(kRig, support, straight, {0, 10, 0}, u, kStepSeconds);
    CHECK(unloaded.motion.forward_m_s == 10);
    u.brake_left = 0;
    u.brake_right = 1;
    CHECK(resolve_tires(kRig, kSupport, straight, {0, 10, 0}, u, kStepSeconds).motion.yaw_body_rad_s < 0);
    u.brake_left = 1;
    const auto stopped = resolve_tires(kRig, kSupport, straight, {0, 0.001, 0}, u, kStepSeconds);
    CHECK(std::abs(stopped.motion.forward_m_s) < 1e-8);
}
} // namespace

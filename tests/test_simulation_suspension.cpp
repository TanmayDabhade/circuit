#include "simulation/environment_state.h"
#include "simulation/simulation_clock.h"
#include "simulation/suspension.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>

namespace {
using namespace circuit::simulation;

TEST_CASE("Three independent struts retain static equilibrium for ten minutes at 60 Hz",
          "[simulation][suspension]") {
    for (double mass_kg : {767.0, 1050.0, 1310.0, 12000.0, 16000.0, 24000.0}) {
        CAPTURE(mass_kg);
        // Synthetic gear: nose 3 m ahead, mains 1 m aft. Moment balance gives a 1/4 nose share.
        // Fixed stiffness for a given weight class, with initial compression set by static balance.
        const double spring = mass_kg < 2000 ? 50000 : 800000;
        const double weight = mass_kg * kStandardGravityM_s2;
        const double nose = weight * 0.25 / spring;
        const double main = weight * 0.375 / spring;
        std::array<StrutInput, 3> legs = {{{{0, 0, -3}, nose, spring, spring * 0.1},
                                           {{-1, 0, 1}, main, spring, spring * 0.1},
                                           {{1, 0, 1}, main, spring, spring * 0.1}}};
        const GearInertia inertia{mass_kg, 4 * mass_kg, 2 * mass_kg};
        GearMotion motion{};
        double drift_m = 0;
        double peak_m = 0;
        for (int tick = 0; tick < 36000; ++tick) {
            motion.vertical_m_s -= kStandardGravityM_s2 * kStepSeconds;
            const auto result = resolve_suspension(legs, inertia, motion, kStepSeconds);
            motion = result.motion;
            drift_m += motion.vertical_m_s * kStepSeconds;
            for (std::size_t i = 0; i < legs.size(); ++i) {
                legs[i].compression_m = result.wheels[i].compression_m;
                peak_m = std::max(peak_m, std::abs(legs[i].compression_m - (i == 0 ? nose : main)));
            }
        }
        // One micrometre is three orders below the geodesy budget.
        CHECK(peak_m < 1e-6);
        CHECK(std::abs(drift_m) < 1e-6);
        CHECK(std::abs(motion.vertical_m_s) < 1e-6);
    }
}

TEST_CASE("An unloaded wheel supplies no force and an asymmetric bump induces roll",
          "[simulation][suspension]") {
    std::array<StrutInput, 3> legs = {
        {{{0, 0, -2}, -0.2, 40000, 5000}, {{-1, 0, 1}, 0.15, 40000, 5000}, {{1, 0, 1}, 0.05, 40000, 5000}}};
    const auto result = resolve_suspension(legs, {1000, 3000, 2000}, {}, kStepSeconds);
    CHECK(result.wheels[0].normal_n == 0);
    CHECK(result.wheels[1].normal_n > result.wheels[2].normal_n);
    CHECK(result.wheels[2].normal_n > 0);
    CHECK(result.motion.roll_body_rad_s < 0);
    CHECK(result.motion.pitch_rad_s < 0);
    const double total = result.wheels[1].normal_n + result.wheels[2].normal_n;
    CHECK_THAT(result.motion.vertical_m_s, Catch::Matchers::WithinAbs(total * kStepSeconds / 1000, 1e-12));
}
} // namespace

namespace {
TEST_CASE("Wheel sampling sees a step below only the left main", "[simulation][suspension]") {
    struct Step final : SurfaceQuery {
        SurfaceSample sample(const GeodeticPosition& p) const override {
            return {p.longitude_rad < -1e-8 ? 0.1 : 0.0, {1, 0, 0}, SurfaceKind::kRunway};
        }
    };
    const LocalFrame frame({0, 0, 0});
    std::array<StrutInput, 3> legs = {{{{0, -1, -3}}, {{-1, -1, 1}}, {{1, -1, 1}}}};
    sample_struts(legs, frame.position_to_ecef({0, 1.05, 0}), frame.ecef_from_local(), Step{});
    // Tangent plane deviation at 3 metres is below one micrometre.
    CHECK(std::abs(legs[0].compression_m + 0.05) < 1e-6);
    CHECK(std::abs(legs[1].compression_m - 0.05) < 1e-6);
    CHECK(std::abs(legs[2].compression_m + 0.05) < 1e-6);
}

TEST_CASE("A two metre per second drop settles without tensile loads", "[simulation][suspension]") {
    std::array<StrutInput, 3> legs = {
        {{{0, 0, -2}, -0.1, 50000, 6000}, {{-1, 0, 1}, -0.1, 50000, 6000}, {{1, 0, 1}, -0.1, 50000, 6000}}};
    GearMotion motion{-2, 0, 0};
    for (int tick = 0; tick < 600; ++tick) {
        motion.vertical_m_s -= kStandardGravityM_s2 * kStepSeconds;
        const auto result = resolve_suspension(legs, {1500, 3000, 1500}, motion, kStepSeconds);
        motion = result.motion;
        for (std::size_t i = 0; i < legs.size(); ++i) {
            auto& leg = legs[i];
            leg.compression_m -= kStepSeconds * (motion.vertical_m_s - leg.arm_body_m.z * motion.pitch_rad_s +
                                                 leg.arm_body_m.x * motion.roll_body_rad_s);
            REQUIRE(result.wheels[i].normal_n >= 0);
            if (tick == 0)
                CHECK(result.wheels[i].normal_n == 0);
        }
    }
    // Symmetric arms carry equal thirds of the weight. Check to a micrometre after settling.
    for (const auto& leg : legs)
        CHECK(std::abs(leg.compression_m - 500 * kStandardGravityM_s2 / 50000) < 1e-6);
    CHECK(std::abs(motion.vertical_m_s) < 1e-6);
}
} // namespace

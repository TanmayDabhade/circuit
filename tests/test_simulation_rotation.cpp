#include "aircraft/aircraft_definition.h"
#include "simulation/aircraft_simulation.h"
#include "simulation/rotation.h"
#include "simulation/standard_atmosphere.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <random>

namespace {
using namespace circuit::simulation;

AircraftConfiguration fighter_profile() {
    return circuit::aircraft::load_aircraft_definition(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                       "assets/aircraft/f16c/aircraft.cfg")
        .value()
        .configuration;
}

struct SeaLevel final : SurfaceQuery {
    SurfaceSample sample(const GeodeticPosition& p) const override {
        return {0, LocalFrame(p).vector_to_ecef({0, 1, 0}), SurfaceKind::kRunway};
    }
};

TEST_CASE("A clean trimmed jet stays within ten metres for five minutes hands off", "[simulation][trim]") {
    const auto c = fighter_profile();
    const GeodeticPosition origin{0, 0, 3000};
    const auto air = standard_atmosphere(origin.height_m);
    const double radius_m = kEarthEquatorialRadiusM + origin.height_m;
    const auto trim = level_trim(c, air, 12000, 200, radius_m);
    REQUIRE(trim);
    CHECK_FALSE(level_trim(c, air, 12000, 0, radius_m));
    CHECK_FALSE(level_trim(c, air, 12000, 20, radius_m));
    const LocalFrame frame(origin);
    AircraftState s;
    s.position_ecef_m = ecef_from_geodetic(origin);
    s.velocity_ecef_m_s = frame.vector_to_ecef({200, 0, 0});
    s.ecef_from_body = frame.ecef_from_local() * local_from_body(std::acos(0.0), trim->alpha_rad, 0);
    s.angle_of_attack_rad = trim->alpha_rad;
    s.gear_extension = 0;
    s.fuel_kg = c.fuel_capacity_kg;
    AircraftControls controls;
    controls.gear_down = false;
    controls.throttle = trim->throttle;
    AircraftSimulation sim(c, s);
    const SeaLevel ground;
    double max_error_m = 0;
    for (int i = 0; i < 300 * 60; ++i) {
        const double h = geodetic_from_ecef(sim.state().position_ecef_m).height_m;
        sim.step(controls, standard_atmosphere(h), ground);
        const double error = geodetic_from_ecef(sim.state().position_ecef_m).height_m - origin.height_m;
        REQUIRE(std::isfinite(error));
        max_error_m = std::max(max_error_m, std::abs(error));
    }
    CHECK(max_error_m <= 10);
    CHECK(sim.state().fuel_kg < s.fuel_kg);
}

TEST_CASE("A million seeded airborne steps retain finite state and unit attitude", "[simulation][stress]") {
    const auto c = fighter_profile();
    const SeaLevel ground;
    std::mt19937 rng(41721);
    std::uniform_real_distribution<double> axis(-1, 1);
    AircraftSimulation sim(c, {});
    for (int run = 0; run < 1000; ++run) {
        const GeodeticPosition origin{run == 0 ? std::acos(0.0) : axis(rng) * 1.57, axis(rng) * 3.14, 15000};
        const LocalFrame frame(origin);
        AircraftState s;
        s.position_ecef_m = ecef_from_geodetic(origin);
        s.ecef_from_body = frame.ecef_from_local() * local_from_body(0, axis(rng) * 1.57, axis(rng) * 3.14);
        s.velocity_ecef_m_s =
            frame.vector_to_ecef({0, run == 0 ? 100.0 : 0.0, run == 0 ? 0.0 : -300 * (1 + axis(rng))});
        s.fuel_kg = run % 10 == 0 ? 0 : c.fuel_capacity_kg;
        sim.reset(s);
        for (int i = 0; i < 1000; ++i) {
            AircraftControls u;
            u.pitch = axis(rng);
            u.roll = axis(rng);
            u.yaw = axis(rng);
            u.throttle = std::abs(axis(rng));
            u.gear_down = axis(rng) > 0;
            sim.step(u, standard_atmosphere(geodetic_from_ecef(sim.state().position_ecef_m).height_m),
                     ground);
            const auto& a = sim.state();
            const double sum = glm::length(a.position_ecef_m) + glm::length(a.velocity_ecef_m_s) +
                               glm::length(a.angular_velocity_body_rad_s) + a.load_factor +
                               a.angle_of_attack_rad + a.sideslip_rad + a.fuel_kg + a.leading_edge_flap_rad +
                               a.trailing_edge_flap_rad + a.elevator + a.aileron + a.rudder + a.throttle +
                               a.gear_extension;
            if (!(std::isfinite(sum) && a.fuel_kg >= 0 &&
                  std::abs(glm::length(a.ecef_from_body) - 1) <= 1e-10 && !a.on_ground)) {
                CAPTURE(run, i);
                FAIL("Invalid airborne state");
            }
        }
    }
    REQUIRE(sim.snapshot().clock.tick == 1000000);
}

TEST_CASE("Rate response maps pilot signs and suppresses pull at the lower of stall and alpha limit",
          "[simulation][rotation]") {
    const auto c = fighter_profile();
    AircraftState s;
    s.elevator = s.aileron = s.rudder = 1;
    AirLoads loads;
    loads.speed_m_s = 150;
    loads.stall_rad = lift_curve(c, s).stall_rad;
    const auto step = [&]() {
        advance_rates(c, s, {}, loads, {0, 0, 0}, {0, 1, 0}, 9.81, 1.0 / kEarthEquatorialRadiusM,
                      kStepSeconds);
    };
    step();
    CHECK(s.angular_velocity_body_rad_s.x > 0);
    CHECK(s.angular_velocity_body_rad_s.y < 0);
    CHECK(s.angular_velocity_body_rad_s.z < 0);
    s.angular_velocity_body_rad_s = {0, 0, 0};
    s.angle_of_attack_rad = loads.stall_rad;
    step();
    CHECK(s.angular_velocity_body_rad_s.x == 0);
    s.angle_of_attack_rad = 0;
    s.load_factor = c.response.max_g;
    step();
    CHECK(s.angular_velocity_body_rad_s.x == 0);
}
} // namespace

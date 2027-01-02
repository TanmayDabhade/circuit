#include "aircraft/aircraft_definition.h"
#include "simulation/aircraft_simulation.h"
#include "simulation/environment_state.h"
#include "simulation/ground_reaction.h"
#include "simulation/simulation_clock.h"
#include <filesystem>

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace {
using namespace circuit::simulation;
struct Plane final : SurfaceQuery {
    // Plane tangent to WGS84 at the equator, longitude zero.
    SurfaceSample sample(const GeodeticPosition& p) const override {
        const auto zero = ecef_from_geodetic({p.latitude_rad, p.longitude_rad, 0});
        const auto up = LocalFrame(p).vector_to_ecef({0, 1, 0});
        return {(kEarthEquatorialRadiusM - zero.x) / up.x, {1, 0, 0}, SurfaceKind::kRunway};
    }
};

GroundRig synthetic_rig() {
    GroundRig rig{};
    // Equal static loading. 0.1 m sag at the test mass of 1500 kg.
    const double spring = 500 * kStandardGravityM_s2 / 0.1;
    rig.struts = {{{{0, -1.1, -2}, 0, spring, 6000},
                   {{-1, -1.1, 1}, 0, spring, 6000},
                   {{1, -1.1, 1}, 0, spring, 6000}}};
    rig.inertia_kg_m2 = {3000, 4000, 1500};
    rig.steer_limit_rad = glm::radians(30.0);
    rig.cornering_per_rad = 10;
    rig.grip = {0.7, 0.7, 0.7};
    return rig;
}

AircraftState stationary(double heading) {
    const LocalFrame frame({0, 0, 0});
    AircraftState s;
    s.position_ecef_m = frame.position_to_ecef({0, 1, 0});
    s.ecef_from_body = frame.ecef_from_local() * local_from_body(heading, 0, 0);
    return s;
}

TEST_CASE("ECEF suspension supports an unpowered aircraft for ten minutes without a position lock",
          "[simulation][wheels]") {
    const auto rig = synthetic_rig();
    auto s = stationary(0.8);
    const auto start = s.position_ecef_m;
    double peak_m = 0;
    for (int i = 0; i < 36000; ++i) {
        s.velocity_ecef_m_s.x -= kStandardGravityM_s2 * kStepSeconds;
        const auto reaction = resolve_ground_reaction(rig, s, 1500, {}, Plane{}, kStepSeconds);
        REQUIRE(reaction.supported);
        s.position_ecef_m += s.velocity_ecef_m_s * kStepSeconds;
        const auto w = s.angular_velocity_body_rad_s;
        const double rate = glm::length(w);
        if (rate > 0)
            s.ecef_from_body =
                glm::normalize(s.ecef_from_body * glm::angleAxis(rate * kStepSeconds, w / rate));
        peak_m = std::max(peak_m, glm::distance(start, s.position_ecef_m));
    }
    // Limit numerical drift to 0.01 mm, well below the 1 mm geodesy budget.
    CHECK(peak_m < 1e-5);
    CHECK(glm::length(s.velocity_ecef_m_s) < 1e-5);
}

TEST_CASE("Coupled ground forces slow the aircraft in its own heading and release unloaded wheels",
          "[simulation][wheels]") {
    auto rig = synthetic_rig();
    rig.centre_from_origin_body_m = {0, 0, -0.4};
    AircraftControls u;
    u.brake_left = u.brake_right = 1;
    for (double heading : {0.0, 0.4, 1.57, 3.14, -1.57}) {
        CAPTURE(heading);
        auto s = stationary(heading);
        const auto nose = s.ecef_from_body * glm::dvec3(0, 0, -1);
        s.velocity_ecef_m_s = 10.0 * nose - glm::dvec3(kStandardGravityM_s2 * kStepSeconds, 0, 0);
        const auto reaction = resolve_ground_reaction(rig, s, 1500, u, Plane{}, kStepSeconds);
        REQUIRE(reaction.supported);
        // Brakes act on two equally loaded mains, each carrying a third of the weight, and take 90% of the
        // grip.
        const double expected = 10 - 0.9 * 0.7 * 2 * kStandardGravityM_s2 * kStepSeconds / 3;
        CHECK_THAT(glm::dot(s.velocity_ecef_m_s, nose), Catch::Matchers::WithinAbs(expected, 1e-6));
        s.position_ecef_m.x += 2;
        const auto velocity = s.velocity_ecef_m_s;
        CHECK_FALSE(resolve_ground_reaction(rig, s, 1500, u, Plane{}, kStepSeconds).supported);
        CHECK(s.velocity_ecef_m_s == velocity);
        s.position_ecef_m.x -= 2;
        s.gear_extension = 0;
        CHECK_FALSE(resolve_ground_reaction(rig, s, 1500, u, Plane{}, kStepSeconds).supported);
        CHECK(s.velocity_ecef_m_s == velocity);
    }
}
} // namespace

namespace {
TEST_CASE("Four sourced wheel profiles balance the full reference weight for ten minutes",
          "[simulation][rig]") {
    for (const char* id : {"c172s", "da40ng", "f16c", "f18c", "f22a", "f35a", "f15e"}) {
        CAPTURE(id);
        const auto loaded = circuit::aircraft::load_aircraft_configuration(
            std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/aircraft" / id / "aircraft.cfg");
        REQUIRE(loaded);
        const auto& c = loaded.value();
        REQUIRE(c.ground_rig);
        const auto& rig = *c.ground_rig;
        const double mass = c.empty_mass_kg + c.payload_mass_kg + c.fuel_capacity_kg;
        auto s = stationary(0.4);
        s.position_ecef_m.x = kEarthEquatorialRadiusM + c.origin_height_m;
        const auto start = s.position_ecef_m;
        double peak = 0;
        for (int tick = 0; tick < 36000; ++tick) {
            s.velocity_ecef_m_s.x -= kStandardGravityM_s2 * kStepSeconds;
            const auto contact = resolve_ground_reaction(rig, s, mass, {}, Plane{}, kStepSeconds);
            REQUIRE(contact.supported);
            if (tick == 0) {
                const double total =
                    contact.support[0].normal_n + contact.support[1].normal_n + contact.support[2].normal_n;
                // Nanometre-scale ECEF subtraction at up to 730 kN/m can cost millinewtons.
                CHECK_THAT(total, Catch::Matchers::WithinAbs(mass * kStandardGravityM_s2, 0.01));
                for (const auto& wheel : contact.support)
                    CHECK(wheel.normal_n > 0);
            }
            s.position_ecef_m += s.velocity_ecef_m_s * kStepSeconds;
            const auto w = s.angular_velocity_body_rad_s;
            const double rate = glm::length(w);
            if (rate > 0)
                s.ecef_from_body =
                    glm::normalize(s.ecef_from_body * glm::angleAxis(rate * kStepSeconds, w / rate));
            peak = std::max(peak, glm::distance(start, s.position_ecef_m));
        }
        CHECK(peak < 1e-5);
        CHECK(glm::length(s.velocity_ecef_m_s) < 1e-5);
    }
}
} // namespace

namespace {
TEST_CASE("Loaded aircraft taxi under power and respond to independent brakes and steering", "[taxi]") {
    for (const char* id : {"c172s", "da40ng", "f16c", "f18c", "f22a", "f35a", "f15e"}) {
        CAPTURE(id);
        const auto loaded = circuit::aircraft::load_aircraft_configuration(
            std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/aircraft" / id / "aircraft.cfg");
        REQUIRE(loaded);
        const auto& c = loaded.value();
        const Plane runway;
        auto initial = parked_state(c, {0, 0, 0}, 0, runway);
        AircraftSimulation sim(c, initial);
        for (int i = 0; i < 36000; ++i)
            sim.step({}, {}, runway);
        CHECK(glm::distance(sim.state().position_ecef_m, initial.position_ecef_m) < 0.001);
        CHECK(std::abs(sim.state().load_factor - 1.0) < 1e-4);
        for (const auto& wheel : sim.state().wheels)
            CHECK(wheel.normal_n > 0);
        AircraftControls power;
        power.throttle = 1;
        for (int i = 0; i < 60; ++i)
            sim.step(power, {}, runway);
        REQUIRE(sim.state().on_ground);
        CHECK(glm::length(sim.state().velocity_ecef_m_s) > 0.5);
        initial.velocity_ecef_m_s = initial.ecef_from_body * glm::dvec3(0, 0, -10);
        sim.reset(initial);
        AircraftControls brake;
        brake.brake_right = 1;
        sim.step(brake, {}, runway);
        CHECK(sim.state().angular_velocity_body_rad_s.y < 0);
        brake.brake_left = 1;
        sim.reset(initial);
        for (int i = 0; i < 60; ++i)
            sim.step(brake, {}, runway);
        CHECK(glm::length(sim.state().velocity_ecef_m_s) < 9);
        sim.reset(initial);
        AircraftControls steer;
        steer.yaw = 1;
        sim.step(steer, {}, runway);
        if (!c.ground_rig->free_caster)
            CHECK(sim.state().angular_velocity_body_rad_s.y < 0);
        else {
            // Its pedals move only the rudder: four times a second towards the yaw rate that goes with the
            // speed, weighted with the dynamic pressure.
            const double ratio = 10.0 / c.response.reference_m_s;
            const double by_rudder =
                -4.0 * kStepSeconds * sim.state().rudder * c.response.yaw_rad_s * ratio * ratio * ratio;
            CHECK_THAT(sim.state().angular_velocity_body_rad_s.y,
                       Catch::Matchers::WithinAbs(by_rudder, 1e-6));
        }
    }
}
TEST_CASE("Touchdown preserves runway speed and emits a single contact event", "[taxi]") {
    const auto loaded = circuit::aircraft::load_aircraft_configuration(
        std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/aircraft/c172s/aircraft.cfg");
    REQUIRE(loaded);
    const Plane runway;
    auto start = parked_state(loaded.value(), {0, 0, 0}, 0, runway);
    start.on_ground = false;
    start.position_ecef_m.x += 0.3;
    start.velocity_ecef_m_s = start.ecef_from_body * glm::dvec3(0, -1, -15);
    AircraftSimulation sim(loaded.value(), start);
    int contacts = 0;
    for (int i = 0; i < 60; ++i) {
        sim.step({}, {}, runway);
        for (const auto& event : sim.events().events()) {
            if (event.kind == SimulationEventKind::kSurfaceContact) {
                ++contacts;
                CHECK(event.value > 0);
                CHECK(glm::length(sim.state().velocity_ecef_m_s) > 14);
            }
        }
    }
    CHECK(contacts == 1);
    CHECK(sim.state().on_ground);
}
} // namespace

namespace {
TEST_CASE("Unloading the last wheel clears telemetry and emits liftoff once", "[taxi]") {
    const auto loaded = circuit::aircraft::load_aircraft_configuration(
        std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/aircraft/c172s/aircraft.cfg");
    REQUIRE(loaded);
    const Plane runway;
    auto start = parked_state(loaded.value(), {0, 0, 0}, 0, runway);
    start.velocity_ecef_m_s = start.ecef_from_body * glm::dvec3(0, 12, -20);
    start.wheels[0].normal_n = 500;
    AircraftSimulation sim(loaded.value(), start);
    sim.step({}, {}, runway);
    REQUIRE_FALSE(sim.state().on_ground);
    REQUIRE(sim.events().events().size() == 1);
    CHECK(sim.events().events()[0].kind == SimulationEventKind::kLiftoff);
    for (const auto& wheel : sim.state().wheels)
        CHECK(wheel.normal_n == 0);
    sim.step({}, {}, runway);
    CHECK(sim.events().events().empty());
    CHECK(glm::length(sim.state().velocity_ecef_m_s) > 20);
}
} // namespace

namespace {
/// Full right pedal for two seconds while rolling at a steady speed.
double held_nose_wheel_rad(const AircraftConfiguration& c, double speed_m_s) {
    const Plane runway;
    auto state = parked_state(c, {0, 0, 0}, 0, runway);
    AircraftControls pedal;
    pedal.yaw = 1;
    for (int i = 0; i < 120; ++i) {
        const double turned = state.nose_wheel_rad;
        state = parked_state(c, {0, 0, 0}, 0, runway);
        state.nose_wheel_rad = turned;
        state.velocity_ecef_m_s = state.ecef_from_body * glm::dvec3(0, 0, -speed_m_s);
        AircraftSimulation sim(c, state);
        sim.step(pedal, {}, runway);
        state = sim.state();
    }
    return state.nose_wheel_rad;
}

TEST_CASE("The nose wheel of a jet follows the pedals up to a speed of its own", "[taxi]") {
    for (const char* id : {"f16c", "f18c", "f22a", "f35a", "f15e"}) {
        CAPTURE(id);
        const auto c =
            circuit::aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                           "assets/aircraft" / id / "aircraft.cfg")
                .value();
        const auto& rig = *c.ground_rig;
        // 70 knots at an F-16's approach speed of 150, and in proportion for the others.
        CHECK_THAT(rig.steer_until_m_s, Catch::Matchers::WithinAbs(c.response.approach_m_s * 70 / 150, 0.1));
        CHECK_THAT(held_nose_wheel_rad(c, 0), Catch::Matchers::WithinAbs(rig.steer_limit_rad, 1e-9));
        const double taxi = held_nose_wheel_rad(c, 10);
        // v^2 / r = 0.3 g with r = wheelbase / tan(angle).
        const double wheelbase = rig.struts[1].arm_body_m.z - rig.struts[0].arm_body_m.z;
        CHECK_THAT(100 * std::tan(taxi) / wheelbase,
                   Catch::Matchers::WithinRel(0.3 * kStandardGravityM_s2, 1e-9));
        CHECK(held_nose_wheel_rad(c, rig.steer_until_m_s - 1) > 0);
        CHECK(held_nose_wheel_rad(c, rig.steer_until_m_s + 0.1) == 0);
    }
}

TEST_CASE("A turned nose wheel straightens in the takeoff run and turns again after landing", "[taxi]") {
    const auto c = circuit::aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                                  "assets/aircraft/f16c/aircraft.cfg")
                       .value();
    const Plane runway;
    auto state = parked_state(c, {0, 0, 0}, 0, runway);
    state.nose_wheel_rad = 0.5;
    state.velocity_ecef_m_s = state.ecef_from_body * glm::dvec3(0, 0, -60);
    AircraftSimulation sim(c, state);
    AircraftControls controls;
    controls.yaw = 0.2;
    sim.step(controls, {}, runway);
    // It is moved there at 1 rad/s, not at once.
    CHECK_THAT(sim.state().nose_wheel_rad, Catch::Matchers::WithinAbs(0.5 - kStepSeconds, 1e-12));
    for (int i = 0; i < 60; ++i)
        sim.step(controls, {}, runway);
    CHECK(sim.state().nose_wheel_rad == 0);
    controls.brake_left = controls.brake_right = 0.5;
    bool locked_above = true;
    for (int i = 0; i < 60 * 60 && glm::length(sim.state().velocity_ecef_m_s) > 5; ++i) {
        const double before = glm::length(sim.state().velocity_ecef_m_s);
        sim.step(controls, {}, runway);
        if (before > c.ground_rig->steer_until_m_s)
            locked_above = locked_above && sim.state().nose_wheel_rad == 0;
    }
    CHECK(locked_above);
    CHECK(sim.state().nose_wheel_rad > 0.01);
    // In the air it is straight.
    state.on_ground = false;
    state.position_ecef_m.x += 500;
    sim.reset(state);
    for (int i = 0; i < 60; ++i)
        sim.step(controls, {}, runway);
    CHECK(sim.state().nose_wheel_rad == 0);
}
} // namespace

#include "simulation/aircraft_simulation.h"
#include "simulation/geodesy.h"

#include <catch_amalgamated.hpp>
#include <cmath>
#include <cstring>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <limits>

using namespace circuit::simulation;
using Catch::Matchers::WithinAbs;

namespace {

/// Level ground at a constant height above the ellipsoid.
class LevelSurface final : public SurfaceQuery {
public:
    explicit LevelSurface(double height_m) : height_m_(height_m) {}
    SurfaceSample sample(const GeodeticPosition& position) const override {
        return {height_m_, LocalFrame(position).vector_to_ecef({0.0, 1.0, 0.0}), SurfaceKind::kRunway};
    }

private:
    double height_m_;
};

AircraftConfiguration test_aircraft() {
    AircraftConfiguration configuration;
    configuration.id = "test";
    configuration.empty_mass_kg = 1000.0;
    configuration.fuel_capacity_kg = 100.0;
    configuration.origin_height_m = 1.5;
    configuration.retractable_gear = true;
    configuration.gear_travel_time_s = 2.0;
    configuration.surface_travel_time_s = 0.25;
    return configuration;
}

AircraftState airborne(const GeodeticPosition& position) {
    AircraftState state;
    state.position_ecef_m = ecef_from_geodetic(position);
    state.ecef_from_body = LocalFrame(position).ecef_from_local();
    return state;
}

void check_vector(const glm::dvec3& actual, const glm::dvec3& expected, double tolerance) {
    INFO("actual " << actual.x << ", " << actual.y << ", " << actual.z);
    CHECK(glm::distance(actual, expected) <= tolerance);
}

constexpr GeodeticPosition kMidLatitude{0.7, -1.9, 0.0};

} // namespace

TEST_CASE("ECEF reference points", "[simulation][geodesy]") {
    check_vector(ecef_from_geodetic({0.0, 0.0, 0.0}), {6378137.0, 0.0, 0.0}, 1e-6);
    check_vector(ecef_from_geodetic({0.0, glm::radians(90.0), 10.0}), {0.0, 6378147.0, 0.0}, 1e-6);
    check_vector(ecef_from_geodetic({glm::radians(90.0), 0.0, 0.0}), {0.0, 0.0, 6356752.314245}, 1e-5);
}

TEST_CASE("Geodetic round trip, poles and antimeridian included", "[simulation][geodesy]") {
    for (const double latitude_deg : {-90.0, -60.0, -0.001, 0.0, 37.5, 89.999, 90.0}) {
        for (const double longitude_deg : {-180.0, -150.0, 0.0, 179.999}) {
            for (const double height_m : {-100.0, 0.0, 20000.0}) {
                const GeodeticPosition in{glm::radians(latitude_deg), glm::radians(longitude_deg), height_m};
                const glm::dvec3 ecef = ecef_from_geodetic(in);
                const GeodeticPosition out = geodetic_from_ecef(ecef);
                CAPTURE(latitude_deg, longitude_deg, height_m);
                check_vector(ecef_from_geodetic(out), ecef, 1e-6);
                CHECK_THAT(out.height_m, WithinAbs(height_m, 1e-6));
            }
        }
    }
}

TEST_CASE("The local frame is east, up, south at the anchor", "[simulation][frames]") {
    const LocalFrame frame({0.0, 0.0, 0.0});
    check_vector(frame.vector_to_ecef({1.0, 0.0, 0.0}), {0.0, 1.0, 0.0}, 1e-12);
    check_vector(frame.vector_to_ecef({0.0, 1.0, 0.0}), {1.0, 0.0, 0.0}, 1e-12);
    check_vector(frame.vector_to_ecef({0.0, 0.0, 1.0}), {0.0, 0.0, -1.0}, 1e-12);

    const LocalFrame other(kMidLatitude);
    check_vector(other.position_to_local(other.position_to_ecef({123.0, 45.0, -678.0})),
                 {123.0, 45.0, -678.0}, 1e-6);
}

TEST_CASE("Heading, pitch and bank signs", "[simulation][frames]") {
    const glm::dvec3 nose(0.0, 0.0, -1.0);
    const glm::dvec3 right_wing(1.0, 0.0, 0.0);
    const double quarter = glm::radians(90.0);
    check_vector(local_from_body(0.0, 0.0, 0.0) * nose, {0.0, 0.0, -1.0}, 1e-12);           // north
    check_vector(local_from_body(quarter, 0.0, 0.0) * nose, {1.0, 0.0, 0.0}, 1e-12);        // east
    check_vector(local_from_body(0.0, quarter, 0.0) * nose, {0.0, 1.0, 0.0}, 1e-12);        // up
    check_vector(local_from_body(0.0, 0.0, quarter) * right_wing, {0.0, -1.0, 0.0}, 1e-12); // right wing down
}

TEST_CASE("Angular velocity is right-handed in body axes", "[simulation][frames]") {
    const PilotRates rates = pilot_rates({0.1, 0.2, 0.3});
    CHECK(rates.pitch_rad_s == 0.1);
    CHECK(rates.yaw_rad_s == -0.2);
    CHECK(rates.roll_rad_s == -0.3);

    // One second at +0.5 rad/s about body +X must pitch the nose up by 0.5 rad.
    AircraftState state = airborne({0.0, 0.0, 5000.0});
    state.angular_velocity_body_rad_s = {0.5, 0.0, 0.0};
    AircraftSimulation simulation(test_aircraft(), state);
    const LevelSurface surface(0.0);
    for (int i = 0; i < kStepsPerSecond; ++i) {
        simulation.step({}, {}, surface);
    }
    const LocalFrame frame({0.0, 0.0, 5000.0});
    const glm::dvec3 nose =
        frame.vector_to_local(simulation.state().ecef_from_body * glm::dvec3(0.0, 0.0, -1.0));
    CHECK_THAT(std::asin(nose.y), WithinAbs(0.5, 1e-9));
    CHECK_THAT(glm::length(simulation.state().ecef_from_body), WithinAbs(1.0, 1e-12));
}

TEST_CASE("Controls are bounded and non-finite input is neutral", "[simulation][controls]") {
    AircraftControls wild;
    wild.pitch = 2.0;
    wild.roll = -7.0;
    wild.yaw = std::numeric_limits<double>::quiet_NaN();
    wild.throttle = std::numeric_limits<double>::infinity();
    wild.brake_left = -1.0;
    wild.flap_setting = -3;
    const AircraftControls safe = sanitized(wild);
    CHECK(safe.pitch == 1.0);
    CHECK(safe.roll == -1.0);
    CHECK(safe.yaw == 0.0);
    CHECK(safe.throttle == 0.0);
    CHECK(safe.brake_left == 0.0);
    CHECK(safe.flap_setting == 0);
}

TEST_CASE("The clock does not drift", "[simulation][clock]") {
    CHECK(SimulationClock{60ULL * 3600 * 24}.seconds() == 86400.0);
}

TEST_CASE("Free fall matches the semi-implicit Euler closed form", "[simulation][integration]") {
    // After n steps: speed = g n h, drop = g h^2 n(n+1)/2, which is g T h / 2 more than the exact g T^2 / 2.
    constexpr int kSteps = 600;
    const GeodeticPosition start{0.7, -1.9, 3000.0};
    AircraftSimulation simulation(test_aircraft(), airborne(start));
    const LevelSurface surface(0.0);
    for (int i = 0; i < kSteps; ++i) {
        simulation.step({}, {}, surface);
    }
    const double time_s = kSteps * kStepSeconds;
    const double drop_m = start.height_m - geodetic_from_ecef(simulation.state().position_ecef_m).height_m;
    CHECK_THAT(glm::length(simulation.state().velocity_ecef_m_s),
               WithinAbs(kStandardGravityM_s2 * time_s, 1e-6));
    CHECK_THAT(drop_m, WithinAbs(0.5 * kStandardGravityM_s2 * time_s * (time_s + kStepSeconds), 1e-5));
}

TEST_CASE("Ground contact stops the aircraft on its wheels and reports the closing speed",
          "[simulation][contact]") {
    const LevelSurface surface(100.0);
    AircraftSimulation simulation(test_aircraft(), airborne({0.7, -1.9, 101.5 + 5.0}));
    int contacts = 0;
    for (int i = 0; i < 120; ++i) {
        simulation.step({}, {}, surface);
        for (const SimulationEvent& event : simulation.events().events()) {
            if (event.kind == SimulationEventKind::kSurfaceContact) {
                ++contacts;
                CHECK(event.tick == simulation.snapshot().clock.tick);
                CHECK_THAT(event.value, WithinAbs(std::sqrt(2.0 * kStandardGravityM_s2 * 5.0), 0.2));
            }
        }
    }
    CHECK(contacts == 1);
    CHECK(simulation.state().on_ground);
    CHECK_THAT(geodetic_from_ecef(simulation.state().position_ecef_m).height_m, WithinAbs(101.5, 1e-6));
}

TEST_CASE("A parked aircraft does not move, whatever the pilot does", "[simulation][contact]") {
    const LevelSurface surface(100.0);
    const AircraftState parked = parked_state(test_aircraft(), kMidLatitude, 1.0, surface);
    AircraftSimulation simulation(test_aircraft(), parked);
    AircraftControls controls;
    controls.pitch = 1.0;
    controls.gear_down = false;
    for (int i = 0; i < 600; ++i) {
        simulation.step(controls, {}, surface);
    }
    CHECK(simulation.state().position_ecef_m == parked.position_ecef_m);
    CHECK(simulation.state().gear_extension == 1.0);
    CHECK(simulation.state().elevator == 1.0);
}

TEST_CASE("Actuators take their travel time and gear reports its locks once", "[simulation][actuators]") {
    AircraftSimulation simulation(test_aircraft(), airborne({0.0, 0.0, 9000.0}));
    const LevelSurface surface(0.0);
    AircraftControls controls;
    controls.roll = 1.0;
    controls.gear_down = false;
    int up_locked_tick = 0;
    for (int tick = 1; tick <= 200; ++tick) {
        simulation.step(controls, {}, surface);
        if (tick == 6) {
            CHECK_THAT(simulation.state().aileron, WithinAbs(0.4, 1e-9));
        }
        for (const SimulationEvent& event : simulation.events().events()) {
            REQUIRE(event.kind == SimulationEventKind::kGearUpLocked);
            CHECK(up_locked_tick == 0);
            up_locked_tick = tick;
        }
    }
    CHECK(std::abs(up_locked_tick - 120) <= 1); // 2 s, give or take the rounding of 120 additions.
}

TEST_CASE("Identical input gives bit-identical state", "[simulation][determinism]") {
    const auto fly = [] {
        AircraftState state = airborne({0.7, -1.9, 4000.0});
        state.velocity_ecef_m_s = {120.0, -35.0, 60.0};
        state.angular_velocity_body_rad_s = {0.1, -0.02, 0.4};
        AircraftSimulation simulation(test_aircraft(), state);
        const LevelSurface surface(0.0);
        AircraftControls controls;
        for (int i = 0; i < 900; ++i) {
            controls.pitch = std::sin(i * 0.05);
            simulation.step(controls, {}, surface);
        }
        return simulation.state();
    };
    const AircraftState a = fly();
    const AircraftState b = fly();
    CHECK(std::memcmp(&a.position_ecef_m, &b.position_ecef_m, sizeof a.position_ecef_m) == 0);
    CHECK(std::memcmp(&a.ecef_from_body, &b.ecef_from_body, sizeof a.ecef_from_body) == 0);
}

TEST_CASE("Snapshots interpolate along the shorter arc and are independent copies",
          "[simulation][snapshot]") {
    SimulationSnapshot snapshot;
    snapshot.previous.position_ecef_m = {0.0, 0.0, 0.0};
    snapshot.current.position_ecef_m = {10.0, 0.0, 0.0};
    snapshot.current.on_ground = true;
    const glm::dquat turned = glm::angleAxis(0.4, glm::dvec3(0.0, 1.0, 0.0));
    snapshot.current.ecef_from_body = -turned; // The same attitude with the opposite sign.

    const AircraftState middle = interpolated(snapshot, 0.5);
    check_vector(middle.position_ecef_m, {5.0, 0.0, 0.0}, 1e-12);
    const glm::dquat expected = glm::angleAxis(0.2, glm::dvec3(0.0, 1.0, 0.0));
    CHECK_THAT(std::abs(glm::dot(middle.ecef_from_body, expected)), WithinAbs(1.0, 1e-12));
    CHECK(middle.on_ground);
    CHECK(interpolated(snapshot, 7.0).position_ecef_m.x == 10.0);
}

TEST_CASE("Reset does not interpolate from the old position", "[simulation][snapshot]") {
    AircraftSimulation simulation(test_aircraft(), airborne({0.0, 0.0, 1000.0}));
    simulation.reset(airborne({0.5, 0.5, 1000.0}));
    CHECK(simulation.snapshot().previous.position_ecef_m == simulation.snapshot().current.position_ecef_m);
}

TEST_CASE("A full event buffer counts what it drops", "[simulation][events]") {
    SimulationEventBuffer buffer;
    for (std::size_t i = 0; i < SimulationEventBuffer::kCapacity; ++i) {
        CHECK(buffer.push({SimulationEventKind::kLiftoff, i, 0.0}));
    }
    CHECK_FALSE(buffer.push({}));
    CHECK(buffer.events().size() == SimulationEventBuffer::kCapacity);
    CHECK(buffer.overflowed() == 1);
}

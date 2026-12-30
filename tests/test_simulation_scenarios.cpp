#include "aircraft/aircraft_definition.h"
#include "simulation/aircraft_simulation.h"
#include "simulation/propulsion.h"
#include "simulation/rotation.h"
#include "simulation/standard_atmosphere.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <glm/trigonometric.hpp>
#include <string>
#include <vector>

namespace {
using namespace circuit::simulation;
struct Segment {
    int start, end;
    double pitch, roll, yaw, throttle_rate;
    bool brake;
};
struct Sample {
    int tick;
    glm::dvec3 position_m;
    double speed_m_s;
    glm::dquat attitude;
    double fuel_kg;
};
struct Scenario {
    std::string id, aircraft;
    bool ground;
    int flaps;
    double throttle, gear, trailing_deg, leading_deg, alpha_rad, speed_m_s;
    glm::dvec3 velocity_m_s;
    double hold_deg;
    bool stop, land;
    std::vector<Segment> commands;
    std::string event;
    int event_tick;
    std::vector<Sample> samples;
};

Scenario load(const std::string& id) {
    std::ifstream data(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "tests/fixtures/flight_checkpoints.txt");
    REQUIRE(data.good());
    Scenario s{};
    while (data >> s.id) {
        int count = 0;
        data >> s.aircraft >> s.ground >> s.flaps >> s.throttle >> s.gear >> s.trailing_deg >>
            s.leading_deg >> s.alpha_rad >> s.speed_m_s >> s.velocity_m_s.x >> s.velocity_m_s.y >>
            s.velocity_m_s.z >> s.hold_deg >> s.stop >> s.land >> count;
        REQUIRE(count > 0);
        s.commands.resize(static_cast<std::size_t>(count));
        for (auto& c : s.commands)
            data >> c.start >> c.end >> c.pitch >> c.roll >> c.yaw >> c.throttle_rate >> c.brake;
        data >> s.event >> s.event_tick >> count;
        REQUIRE(count >= 2);
        s.samples.resize(static_cast<std::size_t>(count));
        for (auto& p : s.samples)
            data >> p.tick >> p.position_m.x >> p.position_m.y >> p.position_m.z >> p.speed_m_s >>
                p.attitude.x >> p.attitude.y >> p.attitude.z >> p.attitude.w >> p.fuel_kg;
        REQUIRE(data);
        if (s.id == id)
            return s;
    }
    FAIL("Missing scenario " << id);
}

struct Runway final : SurfaceQuery {
    SurfaceSample sample(const GeodeticPosition& p) const override {
        return {0, LocalFrame(p).vector_to_ecef({0, 1, 0}), SurfaceKind::kRunway};
    }
};

bool matches(const Sample& expected, const Sample& actual) {
    const double alignment = std::clamp(std::abs(glm::dot(expected.attitude, actual.attitude)), 0.0, 1.0);
    // Level 1 tolerances from VALIDATION.md. Quaternion distance is invariant under q -> -q.
    return glm::distance(expected.position_m, actual.position_m) <= 0.01 &&
           std::abs(expected.speed_m_s - actual.speed_m_s) <= 0.001 &&
           2 * std::acos(alignment) <= glm::radians(0.001) &&
           std::abs(expected.fuel_kg - actual.fuel_kg) <= 0.0001;
}

// Preserve legacy constants and a fixed tangent frame only in this adapter. Shared aerodynamic,
// propulsion and rate functions run in the same axes, with the local frame standing in for ECEF.
constexpr double kGravity = 9.81;
constexpr double kKnots = 1.943844;
constexpr double kDt = kStepSeconds;

EnvironmentState legacy_air(double height_m) {
    EnvironmentState a;
    const double h = std::max(0.0, height_m);
    a.air_density_kg_m3 =
        h < 11000 ? 1.225 * std::pow(1 - 2.2558e-5 * h, 4.2559) : 0.3639 * std::exp(-(h - 11000) / 6341.6);
    a.speed_of_sound_m_s = std::sqrt(1.4 * 287.05 * std::max(288.15 - 0.0065 * h, 216.65));
    return a;
}

struct FlatReplay {
    AircraftState state;
    double speed_m_s = 0;
    double pitch_rad = 0;
    double yaw_rad = 0;
    double since_liftoff_s = 10;
    double gear_command = 0;
    std::string event = "none";
    int event_tick = 0;

    double rotation_speed(const AircraftConfiguration& c) const {
        const auto curve = lift_curve(c, state);
        const double w = 2 * mass_kg(c, state) * kGravity / (1.225 * c.aero.area_m2);
        return std::max(1.1 * std::sqrt(w / curve.peak),
                        0.95 * std::sqrt(w / lift_coefficient(c.aero, curve, c.gear.max_pitch_rad)));
    }

    // Only the equivalence test reproduces the scalar ground speed, unloaded braking and
    // discontinuous liftoff of flight.rs step_ground (N03, P05, P06). G1-G4 own wheel behaviour.
    void ground(const AircraftConfiguration& c, double thrust_n, bool brake, bool stop, int tick) {
        auto& s = state;
        const double v = speed_m_s;
        const double scale = 0.5 * 1.225 * v * v * c.aero.area_m2 / mass_kg(c, s);
        const double cl = lift_coefficient(c.aero, lift_curve(c, s), pitch_rad);
        const double lift = scale * cl;
        const double drag = scale * drag_coefficient(c, s, cl, v / legacy_air(0).speed_of_sound_m_s);
        const double rolling =
            c.gear.mu_paved * std::max(kGravity - lift, 0.0) + c.gear.scrub_per_s * v / (1 + v * v / 100);
        speed_m_s = std::max(
            0.0, v + kDt * (thrust_n / mass_kg(c, s) - drag - rolling - (brake ? c.gear.braking_m_s2 : 0)));
        yaw_rad -= std::clamp(s.rudder + 0.5 * s.aileron, -1.0, 1.0) * c.gear.steering_rad_s *
                   std::min(v / 4, 1.0) / (1 + v / 22) * kDt;
        const double target =
            v > 0.85 * rotation_speed(c) && s.elevator > 0 ? 0.14 * s.elevator : (pitch_rad > 0 ? -0.09 : 0);
        auto& rate = s.angular_velocity_body_rad_s.x;
        rate += (target - rate) * 3 * kDt;
        pitch_rad = std::clamp(pitch_rad + rate * kDt, 0.0, c.gear.max_pitch_rad);
        if (pitch_rad == 0)
            rate = std::max(rate, 0.0);
        if (pitch_rad == c.gear.max_pitch_rad)
            rate = std::min(rate, 0.0);
        s.angle_of_attack_rad = pitch_rad;
        s.ecef_from_body = local_from_body(-yaw_rad, pitch_rad, 0);
        const auto track = glm::dvec3(-std::sin(yaw_rad), 0, -std::cos(yaw_rad));
        s.velocity_ecef_m_s = track * speed_m_s * std::cos(pitch_rad);
        s.position_ecef_m += s.velocity_ecef_m_s * kDt;
        if (lift > 1.02 * kGravity && s.elevator > 0) {
            s.velocity_ecef_m_s = track * speed_m_s;
            s.on_ground = false;
            since_liftoff_s = 0;
            event = "liftoff";
            event_tick = tick;
        } else if (stop && speed_m_s < 0.05 && event == "none") {
            event = "stop";
            event_tick = tick;
        }
    }

    void fly(const AircraftConfiguration& c, const EnvironmentState& air, double thrust_n, int tick,
             bool approach) {
        auto& s = state;
        const auto loads = air_loads(c, s, air, mass_kg(c, s), kGravity);
        const auto up = glm::dvec3(0, 1, 0);
        const auto applied =
            loads.acceleration_m_s2 + s.ecef_from_body * glm::dvec3(0, 0, -thrust_n / mass_kg(c, s));
        const auto acceleration = applied - up * kGravity;
        s.load_factor = glm::dot(applied, s.ecef_from_body * up) / kGravity;
        s.velocity_ecef_m_s += acceleration * kDt;
        since_liftoff_s += kDt;
        advance_rates(c, s, air, loads, acceleration, up, kGravity, 0, kDt, since_liftoff_s);
        const auto rates = s.angular_velocity_body_rad_s;
        const double rate = glm::length(rates);
        if (rate * kDt > 1e-9)
            s.ecef_from_body = glm::normalize(s.ecef_from_body * glm::angleAxis(rate * kDt, rates / rate));
        s.position_ecef_m += s.velocity_ecef_m_s * kDt;
        speed_m_s = glm::length(s.velocity_ecef_m_s);
        pitch_rad = std::asin(std::clamp((s.ecef_from_body * glm::dvec3(0, 0, -1)).y, -1.0, 1.0));
        if (approach && s.position_ecef_m.y <= 0 && event == "none") {
            event = "touchdown";
            event_tick = tick;
        }
    }

    void step(const AircraftConfiguration& c, const Scenario& scenario, AircraftControls u, int tick) {
        auto& s = state;
        if (scenario.hold_deg > 0) {
            if (s.on_ground) {
                if (speed_m_s >= rotation_speed(c))
                    u.pitch = 1;
            } else {
                u.pitch = std::clamp((glm::radians(scenario.hold_deg) - pitch_rad) * 6, -1.0, 1.0);
                if (s.velocity_ecef_m_s.y > 2 && c.retractable_gear)
                    gear_command = 0;
            }
        }
        const auto move = [](double& value, double target, double rate) {
            value += std::clamp(target - value, -rate * kDt, rate * kDt);
        };
        move(s.elevator, u.pitch, 6);
        move(s.aileron, u.roll, 7);
        move(s.rudder, u.yaw, 5);
        s.throttle = u.throttle;
        const auto air = legacy_air(s.position_ecef_m.y);
        const auto engine = engine_output(c, s.throttle, air.air_density_kg_m3, speed_m_s);
        // The source checked exhaustion after burning the entire tick's fuel.
        s.fuel_kg = std::max(0.0, s.fuel_kg - engine.flow_kg_s * kDt);
        const double thrust_n = s.fuel_kg > 0 ? engine.thrust_n : 0;
        if (c.retractable_gear)
            move(s.gear_extension, gear_command, 1 / c.gear_travel_time_s);
        move_flaps(c, s, u.flap_setting, speed_m_s, kDt);
        if (s.on_ground)
            ground(c, thrust_n, u.brake_left > 0, scenario.stop, tick);
        else
            fly(c, air, thrust_n, tick, scenario.land);
    }
};

void replay(const std::string& id) {
    const auto s = load(id);
    const LocalFrame frame({0, 0, 0});
    const auto& start = s.samples.front();
    REQUIRE(start.tick == 0);
    AircraftState initial;
    initial.position_ecef_m = frame.position_to_ecef(start.position_m);
    initial.velocity_ecef_m_s =
        frame.vector_to_ecef(s.ground ? glm::dvec3(0, 0, -s.speed_m_s) : s.velocity_m_s);
    initial.ecef_from_body = frame.ecef_from_local() * start.attitude;
    initial.fuel_kg = start.fuel_kg;
    initial.throttle = s.throttle;
    initial.on_ground = s.ground;
    initial.gear_extension = s.gear;
    initial.leading_edge_flap_rad = glm::radians(s.leading_deg);
    initial.trailing_edge_flap_rad = glm::radians(s.trailing_deg);
    initial.angle_of_attack_rad = s.alpha_rad;
    const auto path =
        std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/aircraft" / s.aircraft / "aircraft.cfg";
    const auto loaded = circuit::aircraft::load_aircraft_configuration(path);
    REQUIRE(loaded);
    auto config = loaded.value();
    REQUIRE(config.id == s.aircraft);
    FlatReplay flat;
    flat.state = initial;
    flat.state.ecef_from_body = start.attitude;
    flat.state.position_ecef_m = start.position_m;
    flat.state.velocity_ecef_m_s = s.velocity_m_s;
    flat.speed_m_s = s.speed_m_s;
    flat.gear_command = s.gear;
    if (s.ground)
        initial.position_ecef_m = frame.position_to_ecef({0, config.origin_height_m, 0});
    AircraftSimulation sim(config, initial);
    Runway runway;
    AircraftControls controls;
    controls.flap_setting = s.flaps;
    controls.gear_down = s.gear > 0;
    controls.throttle = s.throttle;
    // Undo the rounded legacy conversion constant only for the comparison model.
    if (auto* prop = std::get_if<PistonParameters>(&config.engine)) {
        // The historical fixture predates the advance-ratio curve and new static caps.
        prop->reference_rpm = 0;
        prop->static_thrust_n = config.id == "c172s" ? 1700 : 2100;
        prop->trim_m_s = std::round(prop->trim_m_s * 3600 / 1852) / kKnots;
        config.response.approach_m_s = std::round(config.response.approach_m_s * 3600 / 1852) / kKnots;
    }
    int tick = 0;
    for (const auto& point : s.samples) {
        while (tick < point.tick) {
            for (const auto& c : s.commands)
                if (c.start <= tick && tick < c.end) {
                    controls.pitch = c.pitch;
                    controls.roll = c.roll;
                    controls.yaw = c.yaw;
                    controls.throttle =
                        std::clamp(controls.throttle + c.throttle_rate * 0.6 * kStepSeconds, 0.0, 1.0);
                    controls.brake_left = controls.brake_right = c.brake ? 1.0 : 0.0;
                }
            ++tick;
            flat.step(config, s, controls, tick);
            const auto height = geodetic_from_ecef(sim.state().position_ecef_m).height_m;
            sim.step(controls, standard_atmosphere(height), runway);
        }
        const Sample legacy{tick, flat.state.position_ecef_m, flat.speed_m_s, flat.state.ecef_from_body,
                            flat.state.fuel_kg};
        CAPTURE(id, tick, glm::distance(point.position_m, legacy.position_m),
                legacy.speed_m_s - point.speed_m_s, legacy.fuel_kg - point.fuel_kg);
        REQUIRE(matches(point, legacy));
        const auto& a = sim.state();
        const Sample actual{tick, frame.position_to_local(a.position_ecef_m),
                            glm::length(a.velocity_ecef_m_s), frame.local_from_ecef() * a.ecef_from_body,
                            a.fuel_kg};
        REQUIRE(std::isfinite(glm::length(actual.position_m) + actual.speed_m_s + actual.fuel_kg));
        REQUIRE(std::abs(glm::length(actual.attitude) - 1) < 1e-10);
        REQUIRE(actual.fuel_kg >= 0);
    }
    REQUIRE(tick > 0);
    CHECK(sim.snapshot().clock.tick == static_cast<std::uint64_t>(tick));
    CHECK(flat.event == s.event);
    CHECK(std::abs(flat.event_tick - s.event_tick) <= 1);
}
} // namespace

TEST_CASE("Flight scenario ST-1 startup", "[simulation][scenario]") {
    replay("ST-1");
}
TEST_CASE("Flight scenario AC-1 acceleration", "[simulation][scenario]") {
    replay("AC-1");
}
TEST_CASE("Flight scenario AC-2 acceleration", "[simulation][scenario]") {
    replay("AC-2");
}
TEST_CASE("Flight scenario TO-1 takeoff", "[simulation][scenario]") {
    replay("TO-1");
}
TEST_CASE("Flight scenario TO-2 takeoff", "[simulation][scenario]") {
    replay("TO-2");
}
TEST_CASE("Flight scenario CL-1 climb", "[simulation][scenario]") {
    replay("CL-1");
}
TEST_CASE("Flight scenario CL-2 climb", "[simulation][scenario]") {
    replay("CL-2");
}
TEST_CASE("Flight scenario CR-1 cruise", "[simulation][scenario]") {
    replay("CR-1");
}
TEST_CASE("Flight scenario CR-2 cruise", "[simulation][scenario]") {
    replay("CR-2");
}
TEST_CASE("Flight scenario TU-1 sustained_turn", "[simulation][scenario]") {
    replay("TU-1");
}
TEST_CASE("Flight scenario TU-2 sustained_turn", "[simulation][scenario]") {
    replay("TU-2");
}
TEST_CASE("Flight scenario SL-1 stall", "[simulation][scenario]") {
    replay("SL-1");
}
TEST_CASE("Flight scenario SL-2 stall", "[simulation][scenario]") {
    replay("SL-2");
}
TEST_CASE("Flight scenario SS-1 supersonic", "[simulation][scenario]") {
    replay("SS-1");
}
TEST_CASE("Flight scenario FB-1 fuel_burn", "[simulation][scenario]") {
    replay("FB-1");
}
TEST_CASE("Flight scenario FB-2 fuel_burn", "[simulation][scenario]") {
    replay("FB-2");
}
TEST_CASE("Flight scenario AP-1 approach", "[simulation][scenario]") {
    replay("AP-1");
}
TEST_CASE("Flight scenario AP-2 approach", "[simulation][scenario]") {
    replay("AP-2");
}
TEST_CASE("Flight scenario LD-1 landing", "[simulation][scenario]") {
    replay("LD-1");
}
TEST_CASE("Flight scenario LD-2 landing", "[simulation][scenario]") {
    replay("LD-2");
}
TEST_CASE("Flight scenario GH-1 ground_handling", "[simulation][scenario]") {
    replay("GH-1");
}
TEST_CASE("Flight scenario GH-2 ground_handling", "[simulation][scenario]") {
    replay("GH-2");
}

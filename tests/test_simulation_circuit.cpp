#include "aircraft/aircraft_definition.h"
#include "game/flight_rules.h"
#include "simulation/aerodynamics.h"
#include "simulation/aircraft_simulation.h"
#include "simulation/propulsion.h"
#include "world/airfield.h"
#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <numbers>

namespace {
using namespace circuit::simulation;

// At the equator and zero longitude ECEF X is up, Y east and Z north.
// The pilot reads state and commands the regular controls. No state corrections.
struct PatternPilot {
    bool jet;
    double cruise;
    double throttle_bias;
    int leg = 0;
    AircraftControls fly(const AircraftConfiguration& c, const AircraftState& s, double height) {
        const double east = s.position_ecef_m.y;
        const double north = s.position_ecef_m.z;
        const auto v = s.velocity_ecef_m_s;
        const double speed = glm::length(v);
        const double course = std::atan2(v.y, v.z);
        const auto right = s.ecef_from_body * glm::dvec3(1, 0, 0);
        const auto up = s.ecef_from_body * glm::dvec3(0, 1, 0);
        const double bank = std::atan2(-right.x, up.x);

        // Right traffic. Allow for a turn radius at 5 m/s² and intercept final with seven seconds of
        // lookahead.
        const double radius = cruise * cruise / 5;
        if (leg == 0 && north > cruise * 45)
            leg = 1;
        if (leg == 1 && east > 3 * radius)
            leg = 2;
        if (leg == 2 && north < -cruise * 60)
            leg = 3;
        if (leg == 3 && east < 1.1 * radius)
            leg = 4;
        double path = leg * std::numbers::pi / 2;
        if (leg == 4)
            path -= std::clamp(east / (cruise * 7), -.5, .5);
        const double error = std::remainder(path - course, 2 * std::numbers::pi);
        const double aim_bank = std::clamp(2 * error, -.5, .5);
        AircraftControls u;
        u.flap_setting = c.flaps.takeoff_setting;
        u.roll = std::clamp((aim_bank - bank) * 3 / c.response.roll_rad_s, -.7, .7);
        u.yaw = 9.81 * std::sin(bank) / speed / c.response.yaw_rad_s;
        // Capture pattern altitude, follow a 4.5 percent slope, then round out below nine metres.
        const double altitude = jet ? 200 : 80;
        double climb = std::clamp((altitude - height) * .18, -4., jet ? 8. : 2.);
        if (leg == 4) {
            climb =
                std::clamp((std::max(0., -north * .045) - height) * .2 - .045 * cruise, -.07 * cruise, -.7);
            if (height < 9)
                climb = -.7;
        }
        throttle_bias = std::clamp(throttle_bias + (cruise - speed) * .0003, 0., 1.);
        u.throttle = std::clamp(throttle_bias + (cruise - speed) * .12, 0., 1.);
        // Convert climb error to required lift and angle of attack. Offset piston pitch stability near trim.
        const double accel = std::clamp((climb - v.x) * .8, -2., 3.);
        const double lift = (kStandardGravityM_s2 + accel) / std::cos(bank);
        const double scale = .5 * 1.225 * speed * speed * c.aero.area_m2 / mass_kg(c, s);
        const double alpha = (lift / scale - lift_curve(c, s).neutral) / c.aero.cl_alpha_per_rad;
        double pitch = 3 * (alpha - s.angle_of_attack_rad) + 9.81 * std::sin(bank) * std::tan(bank) / speed;
        if (!jet)
            pitch += 3 * (speed / 50) * (s.angle_of_attack_rad - 0.01);
        u.pitch = std::clamp(pitch / (c.response.pitch_rad_s * speed / c.response.reference_m_s), -.8, .8);
        return u;
    }
};

TEST_CASE("A scripted pilot flies the pattern and stops on the runway", "[simulation][circuit]") {
    for (bool jet : {false, true}) {
        const auto id = jet ? "f16c" : "c172s";
        CAPTURE(id);
        const auto c =
            circuit::aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                           "assets/aircraft" / id / "aircraft.cfg")
                .value();
        const circuit::world::RunwayDefinition strip;
        const circuit::world::FlatAirfieldSurface ground({0, 0, 0}, strip);
        const auto start = parked_state(c, {0, 0, 0}, 0, ground);
        AircraftSimulation sim(c, start);
        PatternPilot pilot{jet, jet ? 100. : 40., jet ? .25 : .8};
        AircraftControls u;
        u.throttle = 1;
        u.pitch = 1;
        u.flap_setting = c.flaps.takeoff_setting;
        bool flying = false;
        double peak = 0;
        for (int i = 0; i < 36000; ++i) {
            const auto& s = sim.state();
            if (!s.on_ground)
                flying = true;
            if (flying && s.on_ground)
                break;
            const double height = s.position_ecef_m.x - start.position_ecef_m.x;
            peak = std::max(peak, height);
            if (flying)
                u = pilot.fly(c, s, height);
            sim.step(u, {}, ground);
        }
        REQUIRE(flying);
        REQUIRE(pilot.leg == 4);
        const auto limits = circuit::game::touchdown_limits(c);
        REQUIRE(limits);
        const auto events = sim.events().events();
        const auto contact = std::find_if(events.begin(), events.end(), [](const SimulationEvent& event) {
            return event.kind == SimulationEventKind::kSurfaceContact;
        });
        REQUIRE(contact != events.end());
        const auto below = ground.sample(geodetic_from_ecef(sim.state().position_ecef_m));
        const auto landing = circuit::game::touchdown_from(sim.snapshot().previous, contact->value, below);
        REQUIRE_FALSE(circuit::game::judge(landing, limits.value()));
        REQUIRE(sim.state().on_ground);
        // Clear at least half pattern height and arrive within 2 m/s of level flight vertically.
        CHECK(peak > (jet ? 100 : 40));
        CHECK(std::abs(sim.state().velocity_ecef_m_s.x) < 2);
        u = {};
        u.brake_left = u.brake_right = .92;
        double lateral = 0, longitudinal = 0;
        for (int j = 0; j < 1800; ++j) {
            const auto& a = sim.state();
            lateral = std::max(lateral, std::abs(a.position_ecef_m.y));
            longitudinal = std::max(longitudinal, std::abs(a.position_ecef_m.z));
            u.yaw = std::clamp(-0.02 * a.position_ecef_m.y - 0.08 * a.velocity_ecef_m_s.y, -.1, .1);
            sim.step(u, {}, ground);
        }
        CHECK(lateral < strip.width_m / 2);
        CHECK(longitudinal < strip.length_m / 2);
        CHECK(sim.state().on_ground);
        // Less than one centimetre of travel per second after 30 seconds of braking.
        CHECK(glm::length(sim.state().velocity_ecef_m_s) < .01);
    }
}
} // namespace

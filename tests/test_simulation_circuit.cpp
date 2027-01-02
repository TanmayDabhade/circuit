#include "aircraft/aircraft_definition.h"
#include "aircraft/stores.h"
#include "game/circuit_guide.h"
#include "game/flight_rules.h"
#include "game/weather.h"
#include "simulation/aerodynamics.h"
#include "simulation/aircraft_simulation.h"
#include "simulation/propulsion.h"
#include "world/airfield.h"
#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <string>

namespace {
using namespace circuit::simulation;

// At the equator and zero longitude ECEF X is up, Y east and Z north.
// The pilot reads state and commands the regular controls. No state corrections.
struct PatternPilot {
    bool jet;
    double cruise;
    double throttle_bias;
    double final_speed;
    int leg = 0;
    AircraftControls fly(const AircraftConfiguration& c, const AircraftState& s, double height,
                         const glm::dvec3& wind_ecef_m_s) {
        const double east = s.position_ecef_m.y;
        const double north = s.position_ecef_m.z;
        const auto v = s.velocity_ecef_m_s;
        const double speed = glm::length(v - wind_ecef_m_s);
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
        if (leg == 3 && east < 1.1 * radius) {
            leg = 4;
            cruise = final_speed;
        }
        double path = leg * std::numbers::pi / 2;
        if (leg == 4)
            path -= std::clamp(east / (cruise * 7), -.5, .5);
        const double error = std::remainder(path - course, 2 * std::numbers::pi);
        const double aim_bank = std::clamp(2 * error, -.5, .5);
        AircraftControls u;
        u.flap_setting =
            jet && leg == 4 ? static_cast<int>(c.flaps.settings.size()) - 1 : c.flaps.takeoff_setting;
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

/// As heavy as the launch screen offers it, or clean.
AircraftConfiguration configuration(const std::string& id, bool heaviest) {
    auto c = circuit::aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                            "assets/aircraft" / id / "aircraft.cfg")
                 .value();
    if (!heaviest) {
        return c;
    }
    const auto presets = circuit::aircraft::loadout_presets(circuit::aircraft::carriage_of(id));
    const auto load = std::ranges::max_element(presets, {}, [&](const auto& preset) {
        return circuit::aircraft::takeoff_mass_kg(c, preset.loadout);
    });
    return circuit::aircraft::with_loadout(c, load->loadout);
}

TEST_CASE("The F-35A lands at the published speed and angle of attack", "[simulation][circuit]") {
    // The report on the accident of 19 May 2020 at Eglin: the aircraft should have touched down 50 kt slower
    // than at 202 kt, and with 13.2 degrees. It came back from training, so a quarter of the fuel is assumed.
    const auto c = configuration("f35a", false);
    AircraftState s;
    s.fuel_kg = c.fuel_capacity_kg / 4.0;
    s.trailing_edge_flap_rad = c.flaps.gear_angle_rad;
    const double speed = circuit::game::approach_speed_m_s(c, mass_kg(c, s));
    CHECK_THAT(speed * 3600.0 / 1852.0, Catch::Matchers::WithinAbs(152.0, 1.0));
    const double cl = mass_kg(c, s) * kStandardGravityM_s2 / (0.5 * 1.225 * speed * speed * c.aero.area_m2);
    const double alpha = (cl - lift_curve(c, s).neutral) / c.aero.cl_alpha_per_rad;
    // The lift curve is derived, not measured.
    CHECK_THAT(alpha * 180.0 / std::numbers::pi, Catch::Matchers::WithinAbs(13.2, 1.0));
}

TEST_CASE("The approach speed follows the weight of a jet", "[simulation][circuit]") {
    for (const char* id : {"f16c", "f22a", "f18c", "f35a", "f15e"}) {
        CAPTURE(id);
        for (const bool heaviest : {false, true}) {
            const auto c = configuration(id, heaviest);
            AircraftState s;
            s.trailing_edge_flap_rad = std::max(c.flaps.settings.back().angle_rad, c.flaps.gear_angle_rad);
            s.fuel_kg = c.fuel_capacity_kg;
            const double speed = circuit::game::approach_speed_m_s(c, mass_kg(c, s));
            const double stall = std::sqrt(2.0 * mass_kg(c, s) * kStandardGravityM_s2 /
                                           (1.225 * c.aero.area_m2 * lift_curve(c, s).peak));
            // Transport aircraft keep 1.23 times the stall speed (14 CFR 25.125), fighters fly less: 1.15 is
            // a choice that leaves a third of a g to round out with.
            CHECK(speed > 1.15 * stall);
        }
    }
    const auto trainer = configuration("c172s", false);
    CHECK(circuit::game::approach_speed_m_s(trainer, 900.0) == trainer.response.approach_m_s);
}

TEST_CASE("A scripted pilot flies the pattern and stops on the runway", "[simulation][circuit]") {
    using circuit::game::WindStrength;
    // Also against a wind with gusts, half of which comes from the side.
    const auto strength = GENERATE(WindStrength::kCalm, WindStrength::kModerate);
    CAPTURE(static_cast<int>(strength));
    struct Row {
        const char* id;
        bool heaviest;
    };
    for (const auto& [id, heaviest] :
         {Row{"c172s", false}, Row{"f16c", false}, Row{"f16c", true}, Row{"f22a", false}, Row{"f22a", true},
          Row{"f18c", false}, Row{"f18c", true}, Row{"f35a", false}, Row{"f35a", true}, Row{"f15e", false},
          Row{"f15e", true}}) {
        const bool jet = std::string(id) != "c172s";
        CAPTURE(id, heaviest);
        const auto c = configuration(id, heaviest);
        const circuit::world::RunwayDefinition strip;
        const circuit::world::FlatAirfieldSurface ground({0, 0, 0}, strip);
        const auto start = parked_state(c, {0, 0, 0}, 0, ground);
        AircraftSimulation sim(c, start);
        const double approach = circuit::game::approach_speed_m_s(c, mass_kg(c, start));
        PatternPilot pilot{jet, jet ? 1.3 * approach : 40., jet ? .25 : .8, jet ? approach : 40.};
        circuit::game::Wind wind(strength, std::numbers::pi / 6);
        const LocalFrame local(geodetic_from_ecef(start.position_ecef_m));
        const auto step = [&](const AircraftControls& controls) {
            const auto& s = sim.state();
            EnvironmentState air;
            air.wind_ecef_m_s = local.vector_to_ecef(
                wind.step(s.position_ecef_m.x - start.position_ecef_m.x, glm::length(s.velocity_ecef_m_s)));
            sim.step(controls, air, ground);
            return air.wind_ecef_m_s;
        };
        glm::dvec3 felt(0.0);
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
            if (peak > 10 && s.on_ground) // A gust may set a light aircraft down again at first.
                break;
            const double height = s.position_ecef_m.x - start.position_ecef_m.x;
            peak = std::max(peak, height);
            if (flying)
                u = pilot.fly(c, s, height, felt);
            felt = step(u);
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
        u.brake_left = u.brake_right = 1.0;
        double lateral = 0, longitudinal = 0;
        for (int j = 0; j < 1800; ++j) {
            const auto& a = sim.state();
            lateral = std::max(lateral, std::abs(a.position_ecef_m.y));
            longitudinal = std::max(longitudinal, std::abs(a.position_ecef_m.z));
            u.yaw = std::clamp(-0.02 * a.position_ecef_m.y - 0.08 * a.velocity_ecef_m_s.y, -.6, .6);
            step(u);
        }
        CHECK(lateral < strip.width_m / 2);
        CHECK(longitudinal < strip.length_m / 2);
        CHECK(sim.state().on_ground);
        // Less than one centimetre of travel per second after 30 seconds of braking.
        CHECK(glm::length(sim.state().velocity_ecef_m_s) < .01);
    }
}

TEST_CASE("A jet under full brakes stays straight after a touch of the pedals", "[simulation][circuit]") {
    const circuit::world::FlatAirfieldSurface ground({0, 0, 0}, circuit::world::RunwayDefinition{});
    for (const char* id : {"f16c", "f22a", "f18c", "f35a", "f15e"}) {
        for (const bool heaviest : {false, true}) {
            CAPTURE(id, heaviest);
            const auto c = configuration(id, heaviest);
            auto s = parked_state(c, {0, 0, 0}, 0, ground);
            const double speed = circuit::game::approach_speed_m_s(c, mass_kg(c, s));
            s.velocity_ecef_m_s = s.ecef_from_body * glm::dvec3(0, 0, -speed);
            AircraftSimulation sim(c, s);
            AircraftControls u;
            u.brake_left = u.brake_right = 1.0;
            double turned = 0.0;
            for (int i = 0; i < 60 * 30; ++i) {
                u.yaw = i > 60 && i < 120 ? 0.2 : 0.0;
                sim.step(u, {}, ground);
                const auto nose = sim.state().ecef_from_body * glm::dvec3(0, 0, -1);
                turned = std::max(turned, std::abs(std::atan2(nose.y, nose.z)));
            }
            CHECK(glm::length(sim.state().velocity_ecef_m_s) < 0.01);
            // It follows the pedals by a few degrees. Before, it went round by more than 65.
            CHECK(turned < 10.0 * std::numbers::pi / 180.0);
        }
    }
}
} // namespace

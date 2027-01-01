#include "aircraft/aircraft_definition.h"
#include "aircraft/model_pose.h"
#include "game/cockpit_design.h"
#include "game/cockpit_mesh.h"
#include "game/flight_controls.h"
#include "simulation/aerodynamics.h"
#include "simulation/aircraft_simulation.h"
#include "world/airfield.h"
#include "world/airport_layout.h"
#include "world/terrain_surface.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/matrix.hpp>
#include <optional>
#include <string>

// Sources of the numbers: docs/reference/SPEED_BRAKE_AND_HOOK.md.

using namespace circuit;
using Catch::Matchers::WithinAbs;

namespace {
constexpr double kFootM = 0.3048;
constexpr const char* kJets[] = {"f16c", "f22a", "f18c", "f35a", "f15e"};

simulation::AircraftConfiguration configuration(const std::string& id) {
    return aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                 "assets/aircraft" / id / "aircraft.cfg")
        .value();
}

/// A runway at zero latitude and longitude with one cable across it: there ECEF Y is east and Z north.
class CableRunway final : public simulation::SurfaceQuery {
public:
    explicit CableRunway(double north_m) : north_m_(north_m) {}
    simulation::SurfaceSample sample(const simulation::GeodeticPosition& position) const override {
        return ground_.sample(position);
    }
    std::optional<simulation::ArrestingCable>
    arresting_cable(const simulation::GeodeticPosition& /*position*/) const override {
        return simulation::ArrestingCable{{simulation::kEarthEquatorialRadiusM, -30.0, north_m_},
                                          {simulation::kEarthEquatorialRadiusM, 30.0, north_m_}};
    }

private:
    double north_m_;
    world::FlatAirfieldSurface ground_{{0, 0, 0}, world::RunwayDefinition{}};
};

simulation::AircraftSimulation rolling(const simulation::AircraftConfiguration& c,
                                       const simulation::SurfaceQuery& ground, double speed_m_s) {
    auto state = simulation::parked_state(c, {0, 0, 0}, 0, ground);
    state.velocity_ecef_m_s = state.ecef_from_body * glm::dvec3(0.0, 0.0, -speed_m_s);
    return {c, state};
}

bool caught(const simulation::AircraftSimulation& sim) {
    return std::ranges::any_of(sim.events().events(), [](const simulation::SimulationEvent& event) {
        return event.kind == simulation::SimulationEventKind::kCableCaught;
    });
}
} // namespace

TEST_CASE("An open speed brake adds its drag to every jet", "[simulation][speed_brake]") {
    for (const char* id : kJets) {
        CAPTURE(id);
        const auto c = configuration(id);
        REQUIRE(c.speed_brake);
        simulation::AircraftState shut;
        simulation::AircraftState open;
        open.speed_brake = 1.0;
        simulation::AircraftState half;
        half.speed_brake = 0.5;
        const double clean = simulation::drag_coefficient(c, shut, 0.3, 0.6);
        CHECK_THAT(simulation::drag_coefficient(c, open, 0.3, 0.6) - clean,
                   WithinAbs(c.speed_brake->cd, 1e-12));
        CHECK_THAT(simulation::drag_coefficient(c, half, 0.3, 0.6) - clean,
                   WithinAbs(c.speed_brake->cd / 2.0, 1e-12));
    }
    CHECK_FALSE(configuration("c172s").speed_brake);
    CHECK_FALSE(configuration("c172s").hook);
}

TEST_CASE("The speed brake of the F-16C opens less while the gear is down, until the nose wheel carries",
          "[simulation][speed_brake]") {
    const auto c = configuration("f16c");
    const world::FlatAirfieldSurface ground({0, 0, 0}, world::RunwayDefinition{});
    const auto opened = [&](bool gear_down, double height_m) {
        auto state = simulation::parked_state(c, {0, 0, 0}, 0, ground);
        state.position_ecef_m.x += height_m;
        state.gear_extension = gear_down ? 1.0 : 0.0;
        state.on_ground = height_m == 0.0;
        if (height_m > 0.0) {
            state.velocity_ecef_m_s = state.ecef_from_body * glm::dvec3(0.0, 0.0, -150.0);
        }
        simulation::AircraftSimulation sim(c, state);
        simulation::AircraftControls controls;
        controls.gear_down = gear_down;
        controls.speed_brake = true;
        controls.throttle = 0.3;
        for (int i = 0; i < 180; ++i) { // Longer than the brake takes, and far from the ground.
            sim.step(controls, {}, ground);
        }
        return sim.state().speed_brake;
    };
    CHECK(opened(false, 2000.0) == 1.0);
    CHECK_THAT(opened(true, 2000.0), WithinAbs(43.0 / 60.0, 1e-3)); // 43 of 60 degrees.
    CHECK(opened(true, 0.0) == 1.0);
}

TEST_CASE("A hook on the cable stops every jet within 1,200 feet", "[simulation][hook]") {
    const CableRunway ground(100.0);
    for (const char* id : kJets) {
        for (const double speed_m_s : {40.0, 75.0}) {
            CAPTURE(id, speed_m_s);
            const auto c = configuration(id);
            auto sim = rolling(c, ground, speed_m_s);
            simulation::AircraftControls controls;
            controls.hook_down = true;
            double caught_at = 0.0;
            for (int i = 0; i < 60 * 30; ++i) {
                sim.step(controls, {}, ground);
                if (caught_at == 0.0 && caught(sim)) {
                    caught_at = sim.state().position_ecef_m.z;
                }
            }
            REQUIRE(caught_at > 0.0);
            // The hook trails the middle of the aircraft by less than 7 m, and a step is 1.25 m.
            CHECK_THAT(caught_at, WithinAbs(100.0 + c.hook->tip_body_m.z, 1.5));
            const double run = sim.state().position_ecef_m.z - caught_at;
            CHECK(run > 600 * kFootM);
            CHECK(run <= 1200 * kFootM);
            CHECK(glm::length(sim.state().velocity_ecef_m_s) < 0.01);
            CHECK(sim.state().cable_braking_m_s2 == 0.0);
        }
    }
}

TEST_CASE("The cable holds nothing without a hook on it", "[simulation][hook]") {
    const auto c = configuration("f16c");
    const CableRunway ground(100.0);
    simulation::AircraftControls controls;
    auto up = rolling(c, ground, 60.0);
    for (int i = 0; i < 300; ++i) {
        up.step(controls, {}, ground);
        REQUIRE_FALSE(caught(up)); // Events last one step.
    }
    CHECK(up.state().position_ecef_m.z > 200.0);

    // Raising the hook drops the cable.
    controls.hook_down = true;
    auto raised = rolling(c, ground, 60.0);
    for (int i = 0; i < 180; ++i) {
        raised.step(controls, {}, ground);
    }
    REQUIRE(raised.state().cable_braking_m_s2 > 0.0);
    controls.hook_down = false;
    raised.step(controls, {}, ground);
    raised.step(controls, {}, ground);
    CHECK(raised.state().cable_braking_m_s2 == 0.0);

    // Beside the runway there is no cable.
    auto beside = simulation::parked_state(c, {0, 0, 0}, 0, ground);
    beside.position_ecef_m.y = 40.0;
    beside.velocity_ecef_m_s = beside.ecef_from_body * glm::dvec3(0.0, 0.0, -60.0);
    simulation::AircraftSimulation sim(c, beside);
    controls.hook_down = true;
    for (int i = 0; i < 180; ++i) {
        sim.step(controls, {}, ground);
        REQUIRE_FALSE(caught(sim));
    }
    CHECK(sim.state().position_ecef_m.z > 120.0);
}

TEST_CASE("The keys for hook and speed brake act once per press", "[input]") {
    input::InputState input;
    game::FlightControls controls(1);
    const auto press = [&](input::Key key) {
        input.begin_frame();
        input.set_key(key, true);
        controls.step(input);
        input.begin_frame();
        controls.step(input);
        input.set_key(key, false);
        input.begin_frame();
        return controls.step(input);
    };
    CHECK(press(input::Key::kJ).hook_down);
    const auto both = press(input::Key::kK);
    CHECK((both.hook_down && both.speed_brake));
    CHECK_FALSE(press(input::Key::kJ).hook_down);
    CHECK_FALSE(press(input::Key::kK).speed_brake);
}

TEST_CASE("Hook and speed brakes move the right way on every model", "[aircraft][fleet]") {
    for (const char* id : kJets) {
        CAPTURE(id);
        const auto path = std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/aircraft" / id / "aircraft.cfg";
        const auto model = aircraft::load_aircraft_definition(path).value().model;
        const glm::dmat4 body_from_model = aircraft::body_from_model(model);
        // How far a point one metre behind the hinge moves, in body axes.
        const auto motion = [&](const aircraft::ControlSurface& part, const simulation::AircraftState& s) {
            const glm::dvec4 aft = glm::inverse(body_from_model) * glm::dvec4(0.0, 0.0, 1.0, 0.0);
            const glm::dvec4 edge = glm::dvec4((part.hinge_a + part.hinge_b) / 2.0, 1.0) + aft;
            return glm::dvec3(body_from_model * (aircraft::surface_rotation(part, s) * edge - edge));
        };
        simulation::AircraftState open;
        open.speed_brake = 1.0;
        simulation::AircraftState down;
        down.hook = 1.0;
        bool has_hook = false;
        int brakes = 0;
        for (const auto& part : model.surfaces) {
            CAPTURE(part.node);
            if (part.node == "Hook") {
                has_hook = true;
                CHECK(motion(part, down).y < -0.4);
                CHECK(glm::length(motion(part, open)) < 1e-12);
                continue;
            }
            CHECK((part.hook_rad == 0.0 || part.node.starts_with("Door_Hook")));
            if (part.speed_brake_rad == 0.0) {
                continue;
            }
            ++brakes;
            const glm::dvec3 moved = motion(part, open);
            if (part.node.starts_with("Rudder")) { // Outwards, so that the two cancel.
                CHECK((part.node.ends_with("_R") ? moved.x : -moved.x) > 0.3);
            } else if (part.node.starts_with("Flaperon") || part.node.starts_with("Airbrake_Lower")) {
                CHECK(moved.y < -0.15);
            } else {
                CHECK(moved.y > 0.3);
            }
        }
        CHECK(has_hook);
        CHECK(brakes >= 1);
    }
}

TEST_CASE("Every jet has one switch for its hook", "[cockpit][fleet]") {
    for (const char* id : kJets) {
        CAPTURE(id);
        const auto& design = game::cockpit_design(id);
        const auto item = game::hook_switch(design);
        REQUIRE(item);
        // That of the F-35A is a button and that of the F/A-18C a handle, as in the real ones.
        const std::string_view jet(id);
        CHECK(design.items[*item].kind == (jet == "f35a"   ? game::Kind::kLegendKey
                                           : jet == "f18c" ? game::Kind::kPaddle
                                                           : game::Kind::kToggle));
    }
}

TEST_CASE("Cables lie across both ends of military runways only", "[world][hook]") {
    world::Airfield base;
    base.name = "Example Air Base";
    base.length_m = 3000.0;
    const auto cables = world::arresting_cables(base);
    REQUIRE(cables.size() == 2);
    CHECK_THAT(cables[1], WithinAbs(1500.0 - 1500 * kFootM, 1e-9));
    CHECK(cables[0] == -cables[1]);
    base.name = "Example International Airport";
    CHECK(world::arresting_cables(base).empty());

    const auto terrain =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    const world::TerrainSurface surface(terrain);
    int with_cables = 0;
    for (const world::Airfield& airfield : terrain.airfields()) {
        CAPTURE(airfield.ident);
        const auto at = [&](double along) {
            return surface.arresting_cable(world::geodetic_from_map(
                world::map_from_field(airfield, {0.0, along}), airfield.elevation_m));
        };
        CHECK_FALSE(at(0.0)); // The middle of a runway is far from both.
        for (const double along : world::arresting_cables(airfield)) {
            const auto cable = at(along - 20.0);
            REQUIRE(cable);
            // The chord across a runway: the map projection bends it by far less than a centimetre.
            CHECK_THAT(glm::distance(cable->from_ecef_m, cable->to_ecef_m),
                       WithinAbs(airfield.runway_width_m(), 0.01));
        }
        with_cables += world::arresting_cables(airfield).empty() ? 0 : 1;
    }
    CHECK(with_cables >= 1);
    CHECK(with_cables < 22);
}

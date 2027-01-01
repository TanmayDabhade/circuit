#include "game/air_combat.h"
#include "game/cockpit_design.h"
#include "game/step_input.h"
#include "game/store_meshes.h"
#include "simulation/geodesy.h"
#include <catch_amalgamated.hpp>
#include <glm/gtc/quaternion.hpp>

namespace {
using namespace circuit;
struct Sky final : simulation::SurfaceQuery {
    simulation::SurfaceSample sample(const simulation::GeodeticPosition&) const override {
        return {0, {1, 0, 0}, simulation::SurfaceKind::kTerrain};
    }
};
simulation::AircraftState airborne() {
    simulation::AircraftState state;
    state.position_ecef_m = simulation::ecef_from_geodetic({0, 0, 3000});
    state.ecef_from_body = simulation::LocalFrame({0, 0, 3000}).ecef_from_local();
    return state;
}
TEST_CASE("All five jets acquire a target and expend a single mounted missile", "[combat]") {
    for (auto id : {"f16c", "f18c", "f22a", "f35a", "f15e"}) {
        CAPTURE(id);
        int switches = 0;
        for (const auto& item : game::cockpit_design(id).items) {
            if (item.master_arm) {
                ++switches;
                CHECK(item.kind == game::Kind::kToggle);
                CHECK(game::toggle_position(item, 0) <= 0);
                CHECK(game::toggle_position(item, 1) == 1);
            }
        }
        CHECK(switches == 1);
        auto stores = aircraft::loadout_presets(aircraft::carriage_of(id)).front().loadout;
        auto state = airborne();
        game::AirCombat combat;
        state.on_ground = true;
        combat.step({true, false, true}, state, stores, true, Sky{});
        CHECK_FALSE(combat.armed());
        state.on_ground = false;
        combat.step({true}, state, stores, true, Sky{});
        REQUIRE_FALSE(combat.flying());
        for (int i = 0; i < 60; ++i)
            combat.step({}, state, stores, true, Sky{});
        REQUIRE(combat.locked());
        const auto station = combat.station();
        const auto& fit = stores.at(station);
        const auto area = stores.drag_area_m2();
        const auto mass = stores.mass_kg();
        const auto vertices = game::store_mesh(stores).indices.size();
        const bool bay = stores.carriage().stations[static_cast<std::size_t>(station)].mounting ==
                         aircraft::Mounting::kBay;
        if (bay) {
            combat.step({false, false, true}, state, stores, false, Sky{});
            CHECK_FALSE(combat.flying());
        }
        combat.step({false, false, true}, state, stores, true, Sky{});
        REQUIRE(combat.flying());
        CHECK(stores.remaining(station) == fit.count - 1);
        CHECK(game::store_mesh(stores).indices.size() < vertices);
        // Double rounding when subtracting one store from a full rack.
        CHECK_THAT(mass - stores.mass_kg(), Catch::Matchers::WithinAbs(fit.type->mass_kg, 1e-9));
        CHECK_THAT(area - stores.drag_area_m2(),
                   Catch::Matchers::WithinAbs(bay ? 0.0 : fit.type->drag_area_m2, 1e-12));
        for (int i = 0; i < 320; ++i)
            combat.step({}, state, stores, true, Sky{});
        CHECK(combat.hits() == 1);
        CHECK(combat.misses() == 0);
    }
}
TEST_CASE("Lost radar track misses and mixed loads keep tanks and empty rails", "[combat]") {
    auto stores = aircraft::loadout_from_text("dca").value();
    auto state = airborne();
    game::AirCombat combat;
    combat.step({true}, state, stores, true, Sky{});
    for (int i = 0; i < 60; ++i)
        combat.step({}, state, stores, true, Sky{});
    combat.step({false, false, true}, state, stores, true, Sky{});
    REQUIRE(combat.flying());
    for (int i = 0; i < 60; ++i)
        combat.step({}, state, stores, true, Sky{});
    state.ecef_from_body = state.ecef_from_body * glm::angleAxis(2.0, glm::dvec3(0, 1, 0));
    combat.step({}, state, stores, true, Sky{});
    CHECK(glm::length(combat.missile - combat.previous_missile) < 20.0);
    for (int i = 0; i < 180; ++i)
        combat.step({}, state, stores, true, Sky{});
    CHECK(combat.misses() == 1);
    CHECK(combat.hits() == 0);
    auto twin = aircraft::loadout_from_text("dogfight").value();
    const auto fuel = twin.fuel_kg();
    CHECK_FALSE(twin.release_missile(aircraft::Station::k4));
    CHECK(twin.release_missile(aircraft::Station::k3));
    CHECK(twin.count("AIM-9X") == 7);
    CHECK(twin.release_missile(aircraft::Station::k3));
    CHECK_FALSE(twin.release_missile(aircraft::Station::k3));
    CHECK(twin.fuel_kg() == fuel);
}
} // namespace

namespace {
TEST_CASE("A tap of Space between frames launches once and reaches the opposing jet", "[combat]") {
    using namespace std::chrono_literals;
    for (auto id : {"f16c", "f18c", "f22a", "f35a", "f15e"}) {
        CAPTURE(id);
        auto stores = aircraft::loadout_presets(aircraft::carriage_of(id)).front().loadout;
        auto state = airborne();
        game::AirCombat combat;
        game::StepInput steps;
        input::InputState keyboard;
        keyboard.set_key(input::Key::kSpace, true, 1ms);
        keyboard.set_key(input::Key::kSpace, false, 2ms);
        steps.queue(keyboard);
        int opening = 0;
        int launches = 0;
        bool impact = false;
        for (int i = 0; i < 400; ++i) {
            const auto& keys = steps.advance_to((i + 1) * 16ms);
            const bool away = combat.flying();
            combat.step(game::CombatInput::from_keys(keys, false, combat.armed()), state, stores,
                        opening >= 48, Sky{});
            if (combat.needs_bay(stores))
                ++opening;
            if (!away && combat.flying())
                ++launches;
            if (away && !combat.flying()) {
                CHECK_FALSE(combat.target_visible());
                CHECK(glm::length(combat.missile - combat.target) < 0.01);
                impact = combat.flash() > 0;
            }
            state.position_ecef_m += state.ecef_from_body * glm::dvec3(0, 0, -3);
        }
        CHECK(impact);
        CHECK(launches == 1);
        CHECK(combat.hits() == 1);
    }
}
TEST_CASE("A pending shot cannot transfer to another station or survive disarming", "[combat]") {
    for (bool cycle : {false, true}) {
        auto stores = aircraft::loadout_from_text("dca").value();
        game::AirCombat combat;
        combat.step({true, false, true}, airborne(), stores, true, Sky{});
        REQUIRE(combat.waiting());
        combat.step({!cycle, cycle}, airborne(), stores, true, Sky{});
        CHECK_FALSE(combat.waiting());
        for (int i = 0; i < 90; ++i)
            combat.step({}, airborne(), stores, true, Sky{});
        CHECK_FALSE(combat.flying());
    }
}
} // namespace

namespace {
TEST_CASE("A simulated opposing lock begins and clears on a training pass", "[combat]") {
    auto stores = aircraft::loadout_from_text("dca").value();
    game::AirCombat combat;
    combat.step({true}, airborne(), stores, true, Sky{});
    CHECK_FALSE(combat.tracked());
    for (int i = 0; i < 240; ++i)
        combat.step({}, airborne(), stores, true, Sky{});
    CHECK(combat.tracked());
    for (int i = 0; i < 240; ++i)
        combat.step({}, airborne(), stores, true, Sky{});
    CHECK_FALSE(combat.tracked());
}
} // namespace

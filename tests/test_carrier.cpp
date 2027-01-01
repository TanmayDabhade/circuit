#include "aircraft/aircraft_definition.h"
#include "game/cockpit_readings.h"
#include "game/flight.h"
#include "game/flight_rules.h"
#include "simulation/aircraft_simulation.h"
#include "simulation/propulsion.h"
#include "simulation/rotation.h"
#include "simulation/standard_atmosphere.h"
#include "world/carrier.h"
#include "world/carrier_mesh.h"
#include "world/carrier_surface.h"
#include "world/escorts.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

// Sources of the numbers: docs/reference/AIRCRAFT_CARRIER.md.

using namespace circuit;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

const world::TerrainFunction& terrain() {
    static const auto loaded =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    return loaded;
}

simulation::AircraftConfiguration hornet() {
    return aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                 "assets/aircraft/f18c/aircraft.cfg")
        .value();
}

/// The ship under way, one step at a time as the game moves it.
struct Sea {
    world::CarrierTrack track = world::CarrierTrack::off_sterling();
    world::CarrierSurface surface{world::TerrainSurface(terrain()), track.pose(0.0)};
    int steps = 0;

    void step(simulation::AircraftSimulation& sim, const simulation::AircraftControls& controls) {
        surface.move_to(track.pose(steps * simulation::kStepSeconds));
        sim.step(controls, {}, surface);
        ++steps;
    }
    /// The ship at the end of the last step.
    world::CarrierPose now() const { return track.pose(steps * simulation::kStepSeconds); }
};

simulation::GeodeticPosition on_deck(const world::CarrierPose& carrier,
                                     const world::carrier::DeckPositionM& place, double above_m = 0.0) {
    return simulation::geodetic_from_ecef(carrier.deck_to_ecef(place, above_m));
}

/// Where something is on deck, and how high above it.
glm::dvec3 deck_place(const world::CarrierPose& carrier, const glm::dvec3& ecef_m) {
    const glm::dvec3 local = carrier.ship.position_to_local(ecef_m);
    return {local.x, world::carrier::kLengthM / 2.0 - local.z, local.y - world::carrier::kDeckHeightM};
}

bool has(const simulation::AircraftSimulation& sim, simulation::SimulationEventKind kind) {
    return std::ranges::any_of(sim.events().events(), [&](const auto& event) { return event.kind == kind; });
}

/// Coming down the last metres to the landing area, `closing_m_s` faster than the ship.
simulation::AircraftState over_deck(const world::CarrierPose& carrier, double along_m, double above_m,
                                    double closing_m_s, double sink_m_s, double pitch_rad) {
    const world::FieldFrame landing = carrier.landing_area();
    simulation::AircraftState state;
    state.position_ecef_m = carrier.deck_to_ecef(world::carrier::from_landing_area(along_m), above_m);
    const simulation::LocalFrame here(simulation::geodetic_from_ecef(state.position_ecef_m));
    state.ecef_from_body =
        here.ecef_from_local() * simulation::local_from_body(landing.heading_rad(), pitch_rad, 0.0);
    state.velocity_ecef_m_s =
        carrier.velocity_ecef_m_s + landing.vector_to_ecef({0.0, -sink_m_s, -closing_m_s});
    state.fuel_kg = 1500.0;
    state.gear_extension = 1.0;
    state.hook = 1.0;
    state.angle_of_attack_rad = pitch_rad;
    return state;
}

/// From a mile out with a pilot who keeps both needles in the middle, `high_m` above the glide slope at first
/// and aiming `aim_m` beyond the place for the hook. Ends at rest, or a second after touching without a wire.
game::Flight fly_approach(Sea& sea, const simulation::AircraftConfiguration& aircraft, double high_m,
                          double aim_m = 0.0, bool hook_down = true) {
    using namespace world::carrier;
    const double speed_m_s = aircraft.response.approach_m_s;
    auto state = over_deck(sea.now(), kTouchdownM + aim_m - 1852.0,
                           1852.0 * std::tan(glm::radians(kGlideSlopeDeg)) + 2.5 + high_m, 0.0, 0.0, 0.0);
    const world::FieldFrame course = sea.now().landing_area();
    const auto trim = simulation::level_trim(aircraft, simulation::standard_atmosphere(130.0),
                                             simulation::mass_kg(aircraft, state), speed_m_s,
                                             glm::length(state.position_ecef_m));
    REQUIRE(trim);
    const simulation::LocalFrame here(simulation::geodetic_from_ecef(state.position_ecef_m));
    // Through still air towards where the ship will be: its own way to starboard is the lead.
    const glm::dvec3 drift = course.vector_to_local(sea.now().velocity_ecef_m_s);
    const double lead = std::asin(drift.x / speed_m_s);
    const double heading = course.heading_rad() + lead;
    state.velocity_ecef_m_s = here.vector_to_ecef(
        simulation::local_from_body(heading, glm::radians(-2.8), 0.0) * glm::dvec3(0.0, 0.0, -speed_m_s));
    state.ecef_from_body = here.ecef_from_local() *
                           simulation::local_from_body(heading, trim->alpha_rad - glm::radians(2.8), 0.0);
    state.angle_of_attack_rad = trim->alpha_rad;
    state.throttle = trim->throttle;
    auto flight = game::Flight::create(aircraft, {state, {}}, course).value();

    simulation::AircraftControls controls;
    controls.gear_down = true;
    controls.hook_down = hook_down;
    controls.throttle = trim->throttle;
    bool caught = false;
    int rolling = 0;
    for (int i = 0; i < 60 * 60 && !flight.crash() && (caught || rolling < 60); ++i) {
        const auto& now = flight.simulation().state();
        const auto sight = game::carrier_sight(now, aircraft.hook->tip_body_m, sea.now());
        const simulation::LocalFrame level(simulation::geodetic_from_ecef(now.position_ecef_m));
        const glm::dvec3 nose = level.vector_to_local(now.ecef_from_body * glm::dvec3(0.0, 0.0, -1.0));
        const glm::dvec3 right = level.vector_to_local(now.ecef_from_body * glm::dvec3(1.0, 0.0, 0.0));
        const double climb = level.vector_to_local(now.velocity_ecef_m_s).y;
        const double speed = glm::length(now.velocity_ecef_m_s);
        if (now.on_ground) {
            controls.pitch = 0.0;
            controls.roll = 0.0;
            controls.throttle = caught ? 0.0 : 1.0;
        } else {
            // A pilot who keeps both needles in the middle.
            // Over the deck they swing across, and the pilot holds what there is.
            const bool near = sight.distance_m < 60.0;
            const double above_m = near ? 0.0
                                        : sight.above_path_rad * sight.distance_m -
                                              aim_m * std::tan(glm::radians(kGlideSlopeDeg));
            const double right_m = near ? 0.0 : sight.right_of_line_rad * sight.distance_m;
            const double closing = speed - glm::length(sea.now().velocity_ecef_m_s);
            const double wanted_climb =
                -closing * std::tan(glm::radians(kGlideSlopeDeg)) - std::clamp(0.25 * above_m, -2.0, 2.0);
            controls.pitch = std::clamp(0.12 * (wanted_climb - climb), -0.5, 0.5);
            const double turn = std::remainder(std::atan2(nose.x, -nose.z) - heading, 6.283185307179586);
            const double wanted_turn = std::clamp(-0.006 * right_m, -0.15, 0.15);
            const double bank = std::asin(-right.y);
            controls.roll =
                std::clamp(1.5 * (std::clamp(2.0 * (wanted_turn - turn), -0.3, 0.3) - bank), -0.4, 0.4);
            controls.throttle = std::clamp(trim->throttle + 0.08 * (speed_m_s - speed), 0.0, 1.0);
        }
        sea.surface.move_to(sea.now());
        const world::FieldFrame deck = sea.now().landing_area();
        flight.step(controls, sea.surface, &deck);
        ++sea.steps;
        rolling += flight.landing() ? 1 : 0;
        caught = caught || has(flight.simulation(), simulation::SimulationEventKind::kCableCaught);
    }
    return flight;
}

} // namespace

TEST_CASE("The ship sails its course in open water", "[world][carrier]") {
    const auto track = world::CarrierTrack::off_sterling();
    for (int minute = 0; minute <= 6 * 60; ++minute) {
        const double seconds = minute * 60.0;
        const auto pose = track.pose(seconds);
        REQUIRE_THAT(glm::length(pose.velocity_ecef_m_s), WithinRel(world::carrier::kSpeedM_s, 0.01));
        // The bow points where the ship goes.
        const glm::dvec3 way = pose.ship.vector_to_local(pose.velocity_ecef_m_s);
        REQUIRE_THAT(way.x, WithinAbs(0.0, 1e-6));
        REQUIRE(way.z < 0.0);
        for (const double east_km : {-2.0, 0.0, 2.0}) {
            REQUIRE(terrain().at(track.position_km(seconds) + glm::dvec2(east_km, 0.0)).water);
        }
    }
    // The velocity is that of the position: what stands on the deck stays there.
    const auto before = track.pose(1000.0);
    const auto after = track.pose(1010.0);
    const glm::dvec3 moved = after.ship.position_to_ecef({}) - before.ship.position_to_ecef({});
    // The Earth turns the velocity by v t / R over that time, so the middle of it is what counts.
    const glm::dvec3 velocity = track.pose(1005.0).velocity_ecef_m_s;
    CHECK_THAT(glm::distance(moved, velocity * 10.0), WithinAbs(0.0, 1e-5));
    CHECK_THAT(glm::distance(moved, before.velocity_ecef_m_s * 10.0), WithinAbs(0.0, 2e-3));
}

TEST_CASE("The deck has the published size and its landing area fits on it", "[world][carrier]") {
    using namespace world::carrier;
    double port = 0.0;
    double starboard = 0.0;
    for (int i = 0; i <= 1000; ++i) {
        const auto edges = deck_edges(kLengthM * i / 1000.0);
        REQUIRE(edges);
        port = std::min(port, edges->port_m);
        starboard = std::max(starboard, edges->starboard_m);
    }
    CHECK_THAT(starboard - port, WithinAbs(kDeckWidthM, 0.01));
    CHECK_FALSE(deck_edges(-0.1));
    CHECK_FALSE(deck_edges(kLengthM + 0.1));
    // From the last wire an aircraft needs the whole runout, and its hook trails it by 6 m.
    CHECK(landing_length_m() > kFirstWireM + 3.0 * kWireSpacingM + kRunoutM + 6.0);
    for (int along = 2; along < static_cast<int>(landing_length_m()); ++along) {
        for (const double right : {-kLandingWidthM / 2.0, kLandingWidthM / 2.0}) {
            const DeckPositionM place = from_landing_area(along, right);
            CAPTURE(along, right);
            REQUIRE(on_deck(place));
            for (const IslandBlock& block : island()) {
                REQUIRE(place.x < block.from.x);
            }
        }
    }
}

TEST_CASE("The deck is solid above the water, and the sea is beside it", "[world][carrier]") {
    const Sea sea;
    const auto deck = sea.surface.sample(on_deck(sea.now(), {0.0, 200.0}));
    CHECK(deck.kind == simulation::SurfaceKind::kDeck);
    CHECK_THAT(deck.height_m, WithinAbs(world::carrier::kDeckHeightM, 0.01));
    CHECK(glm::length(deck.velocity_ecef_m_s) > 12.0);
    const auto water = sea.surface.sample(on_deck(sea.now(), {-60.0, 200.0}));
    CHECK(water.kind == simulation::SurfaceKind::kWater);
    CHECK(glm::length(water.velocity_ecef_m_s) == 0.0);
    CHECK_THAT(water.height_m, WithinAbs(0.0, 0.05));
    const auto island = sea.surface.sample(on_deck(sea.now(), {26.0, 130.5}));
    CHECK_THAT(island.height_m - deck.height_m, WithinAbs(43.0, 0.01));
    // On land the airports are as before.
    const world::Airfield& field = terrain().airfields().front();
    const auto runway = sea.surface.sample(world::geodetic_from_map(field.centre_km, 0.0));
    CHECK(runway.kind == simulation::SurfaceKind::kRunway);
}

TEST_CASE("A parked aircraft sails with the ship", "[simulation][carrier]") {
    Sea sea;
    const auto aircraft = hornet();
    const world::carrier::DeckPositionM spot(5.0, 250.0);
    const auto start = sea.now();
    simulation::AircraftSimulation sim(
        aircraft,
        simulation::parked_state(aircraft, on_deck(start, spot), start.ship.heading_rad(), sea.surface));
    simulation::AircraftControls controls;
    controls.brake_left = controls.brake_right = 1.0;
    for (int i = 0; i < 60 * 30; ++i) {
        sea.step(sim, controls);
        REQUIRE(sim.state().on_ground);
    }
    CHECK(glm::distance(sim.state().position_ecef_m, start.deck_to_ecef(spot)) > 380.0);
    const glm::dvec3 place = deck_place(sea.now(), sim.state().position_ecef_m);
    // The struts settle, which rolls it a few centimetres.
    CHECK_THAT(place.x, WithinAbs(spot.x, 0.05));
    CHECK_THAT(place.y, WithinAbs(spot.y, 0.10));
    CHECK_THAT(place.z, WithinAbs(aircraft.origin_height_m, 0.10));
}

TEST_CASE("Each wire stops a Hornet on deck", "[simulation][carrier][hook]") {
    using namespace world::carrier;
    const auto aircraft = hornet();
    for (int wire = 0; wire < kWires; ++wire) {
        CAPTURE(wire);
        Sea sea;
        const double wire_m = kFirstWireM + wire * kWireSpacingM;
        // 135 knots through still air, 110 over the deck. On its wheels just before the wire.
        const double closing = 56.6;
        auto state = over_deck(sea.now(), wire_m - 6.0, aircraft.origin_height_m + 0.02, closing, 0.5,
                               glm::radians(3.0));
        simulation::AircraftSimulation sim(aircraft, state);
        simulation::AircraftControls controls;
        controls.gear_down = true;
        controls.hook_down = true;
        double caught_m_s = 0.0;
        double caught_m = 0.0;
        for (int i = 0; i < 60 * 8; ++i) {
            sea.step(sim, controls);
            for (const auto& event : sim.events().events()) {
                if (event.kind == simulation::SimulationEventKind::kCableCaught) {
                    REQUIRE(caught_m_s == 0.0);
                    caught_m_s = event.value;
                    caught_m = glm::distance(glm::dvec2(deck_place(sea.now(), sim.state().position_ecef_m)),
                                             from_landing_area(0.0));
                }
            }
        }
        // The speed over the deck, not over the Earth.
        CHECK_THAT(caught_m_s, WithinAbs(closing, 1.5));
        // The hook, 5.5 m behind the middle, is at the wire.
        CHECK_THAT(caught_m, WithinAbs(wire_m + 5.5, 1.5));
        const glm::dvec2 rest(deck_place(sea.now(), sim.state().position_ecef_m));
        CHECK(on_deck(rest));
        const double run = glm::distance(rest, from_landing_area(0.0)) - caught_m;
        CHECK(run > 0.8 * kRunoutM);
        CHECK(run <= kRunoutM);
        CHECK_THAT(glm::distance(sim.state().velocity_ecef_m_s, sea.now().velocity_ecef_m_s),
                   WithinAbs(0.0, 0.02));
    }
}

TEST_CASE("With the nose up the hook catches before the wheels touch", "[simulation][carrier][hook]") {
    using namespace world::carrier;
    const auto aircraft = hornet();
    const double pitch = glm::radians(8.0);
    // How far the end of the hook is below the origin.
    const glm::dvec3 tip = glm::angleAxis(pitch, glm::dvec3(1.0, 0.0, 0.0)) * aircraft.hook->tip_body_m;
    const auto fly = [&](double hook_above_deck_m) {
        Sea sea;
        auto state = over_deck(sea.now(), kFirstWireM + kWireSpacingM - tip.z - 2.0,
                               hook_above_deck_m - tip.y, 56.6, 0.0, pitch);
        simulation::AircraftSimulation sim(aircraft, state);
        simulation::AircraftControls controls;
        controls.gear_down = true;
        controls.hook_down = true;
        for (int i = 0; i < 6; ++i) { // To 3.5 m beyond the wire.
            sea.step(sim, controls);
            if (has(sim, simulation::SimulationEventKind::kCableCaught)) {
                return !sim.state().on_ground;
            }
        }
        return false;
    };
    CHECK(fly(0.10));
    CHECK_FALSE(fly(0.60)); // Over the wire, which is at most 5.5 inches high.
}

TEST_CASE("The landing light leads the hook between the wires", "[world][carrier]") {
    using namespace world::carrier;
    const Sea sea;
    const auto pose = sea.now();
    const glm::dvec3 lens = lens_position_m();
    // The eye of a pilot whose hook follows the glide slope, 4.6 m above and 10.5 m ahead of it.
    const double slope = std::tan(glm::radians(kGlideSlopeDeg));
    const double turn = glm::radians(kDeckAngleDeg);
    const glm::dvec3 ahead(-std::sin(turn), 0.0, -std::cos(turn));
    for (const double out_m : {200.0, 1000.0, 2000.0}) {
        CAPTURE(out_m);
        const glm::dvec3 eye =
            ship_from_deck(from_landing_area(kTouchdownM - out_m + 10.5), out_m * slope + 4.6);
        const glm::dvec3 from_lens = eye - lens;
        const double angle = std::atan2(from_lens.y, -glm::dot(from_lens, ahead));
        // In one of the two cells in the middle, which share the glide slope.
        CHECK_THAT(glm::degrees(angle), WithinAbs(kGlideSlopeDeg, 0.02));
    }
    CHECK_THAT(glm::degrees(cell_angle_rad(kCells - 1) - cell_angle_rad(0)), WithinAbs(1.7 - kCellDeg, 1e-9));
    // 14 feet over the stern for the hook.
    CHECK_THAT(kTouchdownM * slope / 0.3048, WithinAbs(14.0, 0.2));
    CHECK(glm::length(pose.ship.position_to_ecef(lens)) > 0.0);
}

TEST_CASE("The needles lead a Hornet from a mile out into a wire", "[game][carrier]") {
    using namespace world::carrier;
    const auto aircraft = hornet();
    for (const double late_m : {0.0, 6.0}) { // On the slope, and above it at first.
        CAPTURE(late_m);
        Sea sea;
        const auto flight = fly_approach(sea, aircraft, late_m);
        INFO((flight.crash() ? game::describe(*flight.crash()) : "no crash"));
        CHECK_FALSE(flight.crash());
        REQUIRE(flight.landing());
        CHECK(flight.landing()->on_deck);
        CAPTURE(flight.landing()->sink_m_s, flight.landing()->centreline_offset_m);
        const int wire = flight.landing()->wire;
        CHECK(wire >= 2); // The needles lead between the second and the third.
        CHECK(wire <= 3);
        const auto grade =
            game::grade_pass(wire, flight.landing()->sink_m_s, flight.landing()->centreline_offset_m);
        CHECK(flight.landing()->score == game::pass_score(grade));
        CHECK(flight.landing()->score >= game::pass_score(game::PassGrade::kOk));
        // Half of the width between the lines, less half a wingspan.
        CHECK(std::abs(flight.landing()->centreline_offset_m) < 6.0);
        const glm::dvec3 rest = deck_place(sea.now(), flight.simulation().state().position_ecef_m);
        CHECK(on_deck(DeckPositionM(rest)));
        CHECK_THAT(glm::distance(flight.simulation().state().velocity_ecef_m_s, sea.now().velocity_ecef_m_s),
                   WithinAbs(0.0, 0.05));
    }
}

TEST_CASE("A landing on deck knows its wire, and without one it is a bolter", "[game][carrier]") {
    const auto aircraft = hornet();
    const auto land = [&](double aim_m, bool hook_down) {
        Sea sea;
        const auto flight = fly_approach(sea, aircraft, 0.0, aim_m, hook_down);
        INFO((flight.crash() ? game::describe(*flight.crash()) : "no crash"));
        REQUIRE(flight.landing());
        CHECK(flight.landing()->on_deck);
        return *flight.landing();
    };
    const auto bolter = land(0.0, false);
    CHECK(bolter.wire == 0);
    CHECK(bolter.score == game::pass_score(game::PassGrade::kBolter));
    // One wire shorter and one longer.
    CHECK(land(-world::carrier::kWireSpacingM, true).wire == 2);
    CHECK(land(world::carrier::kWireSpacingM, true).wire == 4);
}

TEST_CASE("The ship is drawn where it is solid", "[world][carrier]") {
    using namespace world::carrier;
    const auto mesh = world::carrier_mesh();
    REQUIRE(mesh.positions.size() == mesh.normals.size());
    REQUIRE(mesh.positions.size() == mesh.colors.size());
    // Little enough for a PC of some years ago, next to 100,000 triangles for an aircraft.
    CHECK(mesh.indices.size() / 3 < 25'000);
    double highest_over_deck = 0.0;
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        const glm::dvec3 p(mesh.positions[i]);
        REQUIRE(std::isfinite(p.x + p.y + p.z));
        REQUIRE_THAT(glm::length(mesh.normals[i]), WithinAbs(1.0F, 1e-3F));
        // What stands up from the deck more than a wire does is the island, or the stand of the light
        // outside.
        const DeckPositionM place(p.x, kLengthM / 2.0 - p.z);
        const auto edges = deck_edges(place.y);
        if (edges && place.x > edges->port_m + 1.0 && place.x < 18.0) {
            highest_over_deck = std::max(highest_over_deck, p.y - kDeckHeightM);
        }
    }
    CHECK(highest_over_deck < 0.25);
    const auto lights = world::carrier_lights();
    CHECK(lights.positions.size() % 4 == 0);
    CHECK(lights.positions.size() / 4 > 60);
}

TEST_CASE("The catapults fit on the deck", "[world][carrier][catapult]") {
    using namespace world::carrier;
    REQUIRE(catapults().size() == 4);
    for (const CatapultTrack& track : catapults()) {
        CHECK_THAT(glm::distance(track.from, track.to), WithinAbs(kStrokeM, 1e-9));
        // Main wheels 3.1 m apart, and the tail with its hook behind the shuttle.
        const DeckPositionM way = glm::normalize(track.to - track.from);
        for (const double side : {-1.6, 1.6}) {
            CHECK(on_deck(track.to + DeckPositionM(way.y, -way.x) * side));
            CHECK(on_deck(track.from - way * 11.0 + DeckPositionM(way.y, -way.x) * side));
        }
    }
}

namespace {

/// A Hornet on a catapult, as a flight from the ship starts on the first one.
simulation::AircraftSimulation on_catapult(const Sea& sea, const simulation::AircraftConfiguration& aircraft,
                                           std::size_t index, double short_of_shuttle_m = 0.0) {
    const world::carrier::CatapultTrack& track = world::carrier::catapults()[index];
    const glm::dvec2 way = glm::normalize(track.to - track.from);
    // The nose wheel is 4.62 m ahead of the origin: wheels.nose_forward_m.
    const auto place = on_deck(sea.now(), track.from - way * (4.62 + short_of_shuttle_m));
    const double heading = sea.now().ship.heading_rad() + std::atan2(way.x, way.y);
    return {aircraft, simulation::parked_state(aircraft, place, heading, sea.surface)};
}

} // namespace

TEST_CASE("A catapult throws a Hornet off the ship fast enough to fly", "[simulation][carrier][catapult]") {
    using namespace world::carrier;
    // With missiles, and at the published 51,900 lb at most.
    for (const double payload_kg : {670.0, 51'900 * 0.45359237 - 10'400.0 - 4'930.0}) {
        for (std::size_t i = 0; i < catapults().size(); ++i) {
            const double pull = i % 2 == 0 ? 0.4 : 1.0; // The key gives all of it.
            CAPTURE(payload_kg, i, pull);
            auto aircraft = hornet();
            aircraft.payload_mass_kg = payload_kg;
            Sea sea;
            auto sim = on_catapult(sea, aircraft, i);
            simulation::AircraftControls controls;
            controls.throttle = 1.0;
            double end_m_s = 0.0;
            double lowest_m = 1e9;
            int stroke_steps = 0;
            for (int step = 0; step < 60 * 15; ++step) {
                sea.step(sim, controls);
                stroke_steps += sim.state().catapult == simulation::CatapultPhase::kStroke ? 1 : 0;
                for (const auto& event : sim.events().events()) {
                    if (event.kind == simulation::SimulationEventKind::kCatapultLetGo) {
                        end_m_s = event.value;
                        controls.pitch = pull; // The pilot takes the stick.
                        const glm::dvec2 origin(deck_place(sea.now(), sim.state().position_ecef_m));
                        // It is noticed up to a step after the end, and seen here a step later.
                        const double behind_m = glm::distance(origin, catapults()[i].to);
                        CHECK(behind_m < 4.62 + 0.1);
                        CHECK(behind_m > 4.62 - 2.0 * end_m_s / 60.0 - 0.1);
                    }
                }
                if (end_m_s > 0.0) {
                    lowest_m = std::min(lowest_m, deck_place(sea.now(), sim.state().position_ecef_m).z);
                }
            }
            // Not more than the catapult has: 80,000 lb at 140 knots. The struts add a little.
            const double most = std::sqrt(2.0 * kCatapultEnergyJ / (15'330.0 + payload_kg));
            CHECK(end_m_s > 55.0);
            CHECK(end_m_s < most + 0.5);
            // At an even pull the stroke takes 2 L / v.
            CHECK_THAT(stroke_steps / 60.0, WithinAbs(2.0 * kStrokeM / end_m_s, 0.1));
            // It sinks by less than half the height of the deck, then climbs away.
            CHECK(lowest_m - aircraft.origin_height_m > -kDeckHeightM / 2.0);
            CHECK(deck_place(sea.now(), sim.state().position_ecef_m).z > 100.0);
            CHECK_FALSE(sim.state().on_ground);
        }
    }
}

TEST_CASE("The catapult waits for full throttle and free brakes", "[simulation][carrier][catapult]") {
    const auto aircraft = hornet();
    Sea sea;
    auto sim = on_catapult(sea, aircraft, 0);
    const auto run = [&](double throttle, double brake, double seconds) {
        simulation::AircraftControls controls;
        controls.throttle = throttle;
        controls.brake_left = controls.brake_right = brake;
        for (int i = 0; i < static_cast<int>(seconds * 60.0); ++i) {
            sea.step(sim, controls);
        }
    };
    run(0.0, 0.0, 5.0);
    CHECK(sim.state().catapult == simulation::CatapultPhase::kHeld);
    const glm::dvec3 before = deck_place(sea.now(), sim.state().position_ecef_m);
    run(0.9, 0.0, 5.0);
    run(1.0, 1.0, 5.0);
    run(1.0, 0.0, 1.9);
    CHECK(sim.state().catapult == simulation::CatapultPhase::kHeld);
    // Held back against 158 kN. Only the struts give.
    CHECK_THAT(glm::distance(before, deck_place(sea.now(), sim.state().position_ecef_m)),
               WithinAbs(0.0, 0.1));
    run(1.0, 0.0, 0.3);
    CHECK(sim.state().catapult == simulation::CatapultPhase::kStroke);

    // Without a launch bar, and behind the shuttle, nothing takes hold.
    auto other = aircraft;
    other.launch_bar = false;
    Sea calm;
    auto without = on_catapult(calm, other, 0);
    auto behind = on_catapult(calm, aircraft, 0, 3.0);
    for (int i = 0; i < 60; ++i) {
        calm.step(without, {});
        behind.step({}, {}, calm.surface);
    }
    CHECK(without.state().catapult == simulation::CatapultPhase::kFree);
    CHECK(behind.state().catapult == simulation::CatapultPhase::kFree);
}

TEST_CASE("A flight starts on the catapult of the ship", "[game][carrier][catapult]") {
    Sea sea;
    const auto pose = sea.now();
    const world::Airfield& airport = terrain().airfields().front();
    const world::FieldFrame field = game::field_frame(airport);
    REQUIRE((game::start_from_name("carrier") == game::StartPlace::kCarrier));
    const auto start =
        game::flight_start(game::StartPlace::kCarrier, hornet(), airport, field, sea.surface, &pose);
    REQUIRE(start);
    auto flight = game::Flight::create(hornet(), start.value(), field).value();
    simulation::AircraftControls controls;
    for (int i = 0; i < 60 * 15; ++i) {
        sea.surface.move_to(sea.now());
        const world::FieldFrame deck = sea.surface.carrier().landing_area();
        controls.throttle = i > 60 ? 1.0 : 0.0;
        controls.pitch = i > 60 * 6 ? 0.4 : 0.0;
        flight.step(controls, sea.surface, &deck);
        ++sea.steps;
        REQUIRE_FALSE(flight.crash());
    }
    CHECK(flight.has_flown());

    auto without_bar = hornet();
    without_bar.launch_bar = false;
    CHECK_FALSE(
        game::flight_start(game::StartPlace::kCarrier, without_bar, airport, field, sea.surface, &pose));
    CHECK_FALSE(game::flight_start(game::StartPlace::kCarrier, hornet(), airport, field, sea.surface));
}

TEST_CASE("The escorts keep their stations in open water, clear of the approach", "[world][carrier]") {
    const auto track = world::CarrierTrack::off_sterling();
    for (int minute = 0; minute <= 6 * 60; minute += 5) {
        const auto carrier = track.pose(minute * 60.0);
        for (const world::Escort& escort : world::escorts()) {
            const auto ship = world::escort_frame(carrier, escort);
            const auto place = simulation::geodetic_from_ecef(ship.position_to_ecef(glm::dvec3(0.0)));
            CAPTURE(minute, escort.number, world::map_from_geodetic(place).x,
                    world::map_from_geodetic(place).y);
            CHECK(terrain().at(world::map_from_geodetic(place)).water);
            REQUIRE_THAT(place.height_m, WithinAbs(0.0, 1e-3)); // On the water, not on the carrier's plane.
        }
    }
    const auto carrier = track.pose(0.0);
    const auto landing = carrier.landing_area();
    for (const world::Escort& escort : world::escorts()) {
        CAPTURE(escort.number);
        const glm::dvec3 ship =
            landing.position_to_local(world::escort_frame(carrier, escort).position_to_ecef(glm::dvec3(0.0)));
        // A right-hand or left-hand miss of 300 m from the line of the approach and of a bolter.
        CHECK(std::abs(ship.x) - world::escort_length_m(escort.kind) / 2.0 > 300.0);
    }
}

TEST_CASE("The escorts have the published size and are solid where they are drawn", "[world][carrier]") {
    using world::EscortClass;
    // 509 1/2 and 567 ft long, 66 1/2 and 55 ft wide.
    for (const auto& [kind, length_m, beam_m] :
         {std::tuple{EscortClass::kDestroyer, 155.3, 20.3}, std::tuple{EscortClass::kCruiser, 172.8, 16.8}}) {
        const auto& escort = *std::ranges::find(world::escorts(), kind, &world::Escort::kind);
        const auto mesh = world::escort_mesh(escort);
        REQUIRE(mesh.positions.size() == mesh.normals.size());
        REQUIRE(mesh.positions.size() == mesh.colors.size());
        CHECK(mesh.indices.size() / 3 < 5'000); // Four of them, next to 100,000 for an aircraft.
        glm::dvec3 low(1e9);
        glm::dvec3 high(-1e9);
        for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
            const glm::dvec3 p(mesh.positions[i]);
            REQUIRE_THAT(glm::length(mesh.normals[i]), WithinAbs(1.0F, 1e-3F));
            low = glm::min(low, p);
            high = glm::max(high, p);
            if (p.y < 2.0 || p.y > 15.0 || std::abs(p.z) > 0.35 * length_m) {
                continue; // The flare, the bow, and the masts with their yards are thinner than what is
                          // solid.
            }
            double solid_m = 0.0;
            for (const double x : {-0.1, 0.1}) {
                for (const double z : {-0.1, 0.1}) {
                    solid_m = std::max(solid_m, world::escort_height_m(kind, p.x + x, p.z + z).value_or(0.0));
                }
            }
            CHECK(solid_m > p.y - 0.1);
        }
        CHECK_THAT(high.z - low.z, WithinAbs(length_m, 0.5));
        CHECK_THAT(high.x - low.x, WithinAbs(beam_m, 0.3));
        CHECK_FALSE(world::escort_height_m(kind, beam_m, 0.0));
        CHECK_FALSE(world::escort_height_m(kind, 0.0, length_m));
    }
}

TEST_CASE("An aircraft cannot fly through an escort", "[world][carrier]") {
    Sea sea;
    const world::Escort& guard = world::escorts().front();
    const auto ship = world::escort_frame(sea.now(), guard);
    const auto inside = simulation::geodetic_from_ecef(ship.position_to_ecef({0.0, 10.0, -20.0}));
    const auto sample = sea.surface.sample(inside);
    CHECK(sample.height_m > 15.0);
    CHECK(sample.kind != simulation::SurfaceKind::kDeck); // Not to land on.
    CHECK(sample.kind != simulation::SurfaceKind::kWater);
    const auto beside = simulation::geodetic_from_ecef(ship.position_to_ecef({30.0, 10.0, -20.0}));
    CHECK(sea.surface.sample(beside).kind == simulation::SurfaceKind::kWater);
}

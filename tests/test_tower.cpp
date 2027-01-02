#include "aircraft/aircraft_definition.h"
#include "game/flight.h"
#include "game/flight_start.h"
#include "game/tower.h"
#include "halden.h"
#include "world/airfield.h"
#include "world/taxi_route.h"

#include <algorithm>
#include <array>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>

using namespace circuit;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;
using game::Clearance;
using game::Tower;
using game::TowerTraffic;
using world::TaxiStep;
using Kind = world::TaxiNode::Kind;

namespace {

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction loaded =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    return loaded;
}

const world::TaxiNode& node(const world::AirportLayout& layout, int index) {
    return layout.nodes.at(static_cast<std::size_t>(index));
}

TowerTraffic standing(double x, double y, double heading_deg = 0.0) {
    return {{x, y}, glm::radians(heading_deg), 0.0, true};
}

} // namespace

TEST_CASE("There is a shortest way from every stand to every holding position", "[world][taxi]") {
    for (const world::Airfield& airfield : terrain().airfields()) {
        const auto layout = world::airport_layout(airfield);
        for (const int stand : layout.stands) {
            for (int hold = 0; hold < static_cast<int>(layout.nodes.size()); ++hold) {
                if (node(layout, hold).kind != Kind::kHold) {
                    continue;
                }
                CAPTURE(airfield.ident, stand, hold);
                const glm::dvec2 from = node(layout, stand).position_m;
                const glm::dvec2 to = node(layout, hold).position_m;
                const auto route = world::find_taxi_route(layout, from, 0.0, hold);
                REQUIRE(route.points.size() >= 3);
                CHECK(route.points.front() == from);
                CHECK(route.points.back() == to);
                // 100 m from the stand to the taxiway, along it, and 90 m to the holding position.
                CHECK_THAT(route.length_m(), WithinAbs(100.0 + std::abs(from.y - to.y) + 90.0, 1e-6));
                for (const glm::dvec2& point : route.points) {
                    CHECK(std::abs(point.x) >= 90.0); // Never over the runway.
                }
            }
        }
    }
}

TEST_CASE("After landing the way off the runway is ahead", "[world][taxi]") {
    const auto layout = world::airport_layout(halden());
    const int stand = layout.stands.front(); // Near the middle, so turning round would be shorter.
    // Just past the exit at 500 m, rolling north: on to the one at 1,470 m.
    const auto ahead = world::find_taxi_route(layout, {2.0, 600.0}, 0.05, stand);
    REQUIRE(ahead.points.size() > 2);
    CHECK(ahead.points[0] == glm::dvec2(0.0, 600.0));
    CHECK(ahead.points[1] == glm::dvec2(0.0, 1470.0));
    // Facing south it is the one at 500 m.
    const auto back = world::find_taxi_route(layout, {2.0, 600.0}, std::numbers::pi, stand);
    CHECK(back.points[1] == glm::dvec2(0.0, 500.0));
    // Past the last exit there is only turning round.
    CHECK_FALSE(world::find_taxi_route(layout, {0.0, 1490.0}, 0.0, stand).points.empty());
}

TEST_CASE("The next turn is announced with its distance", "[world][taxi]") {
    const world::TaxiRoute route{
        {{280.0, 0.0}, {180.0, 0.0}, {180.0, -500.0}, {180.0, -1470.0}, {90.0, -1470.0}}};
    const auto step = [&](double x, double y) { return world::next_taxi_step(route, {x, y}); };
    CHECK((step(280.0, 0.0).then == TaxiStep::Then::kLeft)); // West, then south.
    CHECK_THAT(step(240.0, 3.0).distance_m, WithinAbs(60.0, 1e-9));
    CHECK((step(180.0, -100.0).then == TaxiStep::Then::kRight));         // South, then west.
    CHECK_THAT(step(181.0, -100.0).distance_m, WithinAbs(1370.0, 1e-9)); // Straight through the junction.
    CHECK((step(150.0, -1470.0).then == TaxiStep::Then::kArrive));
    CHECK_THAT(step(150.0, -1470.0).distance_m, WithinAbs(60.0, 1e-9));
}

TEST_CASE("The tower takes a pilot from the stand around to the stand", "[game][tower]") {
    Tower tower(halden());
    const std::vector<TowerTraffic> nobody;
    CHECK(tower.taxi_prompt(standing(280.0, 22.5, 270.0)) == "Call the tower with <T>");

    const auto taxi = tower.call(standing(280.0, 22.5, 270.0), nobody);
    CHECK((taxi.clearance == Clearance::kTaxiToRunway));
    CHECK(taxi.text == "Taxi to the holding position of runway 09R");
    CHECK(tower.route().points.back() == glm::dvec2(90.0, -1470.0));
    CHECK(tower.taxi_prompt(standing(280.0, 22.5, 270.0)) == "Taxi 100 m, then turn left");
    CHECK(tower.taxi_prompt(standing(95.0, -1470.0, 270.0)) == "Stop here and call the tower with <T>");

    // On the way there is nothing to hold for yet: the same clearance again.
    CHECK((tower.call(standing(180.0, -700.0, 180.0), nobody).clearance == Clearance::kTaxiToRunway));
    CHECK((tower.call(standing(95.0, -1470.0, 270.0), nobody).clearance == Clearance::kTakeoff));
    CHECK((tower.call(standing(0.0, -1380.0), nobody).clearance == Clearance::kTakeoff)); // Lined up.

    const TowerTraffic flying{{0.0, -5000.0}, 0.0, 250.0, false};
    CHECK((tower.call(flying, nobody).clearance == Clearance::kLand));
    // On the left downwind the runway is to the left: 4 km are 2 miles.
    CHECK(tower.call({{-4000.0, 0.0}, glm::radians(180.0), 450.0, false}, nobody)
              .text.find("at your 9 o'clock, 2 miles") != std::string::npos);
    CHECK(tower.call({{0.0, -9260.0}, 0.0, 450.0, false}, nobody).text.find("at your 12 o'clock, 5 miles") !=
          std::string::npos);

    const auto home = tower.call(standing(0.0, 300.0), nobody);
    CHECK((home.clearance == Clearance::kTaxiToStand));
    CHECK_THAT(home.text, ContainsSubstring("stand 16")); // The nearest to the exit at 500 m.
    CHECK(tower.route().points.back() == glm::dvec2(280.0, 337.5));
    // Parked again, the next call is for another flight.
    CHECK((tower.call(standing(280.0, 337.5, 270.0), nobody).clearance == Clearance::kTaxiToRunway));
}

TEST_CASE("The tower keeps aircraft apart", "[game][tower]") {
    const TowerTraffic at_hold = standing(95.0, -1470.0, 270.0);
    const TowerTraffic flying{{0.0, -5000.0}, 0.0, 250.0, false};
    struct Row {
        const char* what;
        TowerTraffic other;
        Clearance departure, arrival;
    };
    const std::array rows = {
        Row{"on the runway", standing(0.0, 200.0), Clearance::kHoldPosition, Clearance::kExpectGoAround},
        Row{"not clear of it yet", standing(60.0, 500.0, 90.0), Clearance::kHoldPosition,
            Clearance::kExpectGoAround},
        Row{"at another holding position", standing(90.0, 500.0, 270.0), Clearance::kTakeoff,
            Clearance::kLand},
        Row{"on a stand", standing(280.0, 22.5), Clearance::kTakeoff, Clearance::kLand},
        Row{"on final", {{20.0, -4000.0}, 0.0, 140.0, false}, Clearance::kHoldPosition, Clearance::kLand},
        Row{"about to touch down",
            {{0.0, -1200.0}, 0.0, 3.0, false},
            Clearance::kHoldPosition,
            Clearance::kLand},
        Row{"on downwind", {{-4000.0, 0.0}, 3.1, 450.0, false}, Clearance::kTakeoff, Clearance::kLand},
        Row{"departed", {{0.0, 2500.0}, 0.0, 200.0, false}, Clearance::kTakeoff, Clearance::kLand},
    };
    for (const Row& row : rows) {
        CAPTURE(row.what);
        Tower tower(halden());
        CHECK((tower.call(at_hold, std::array{row.other}).clearance == row.departure));
        CHECK((tower.call(flying, std::array{row.other}).clearance == row.arrival));
    }
}

TEST_CASE("No two aircraft get the same stand", "[game][tower]") {
    Tower tower(halden());
    tower.observe({{0.0, 0.0}, 0.0, 100.0, false});
    std::vector<TowerTraffic> parked;
    for (int i = 0; i < 16; ++i) {
        REQUIRE((tower.call(standing(0.0, 300.0), parked).clearance == Clearance::kTaxiToStand));
        parked.push_back({tower.route().points.back(), 0.0, 0.0, true});
    }
    CHECK((tower.call(standing(0.0, 300.0), parked).clearance == Clearance::kHoldPosition));
}

TEST_CASE("A flight can start on a stand", "[game][start]") {
    const auto f16 = aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                           "assets/aircraft/f16c/aircraft.cfg")
                         .value();
    const world::FlatAirfieldSurface ground({0.0, -2.6, 0.0}, {}, world::airport_layout(halden()));
    CHECK((game::start_from_name("stand") == game::StartPlace::kStand));
    CHECK(game::name_of(game::StartPlace::kStand) == "stand");
    const auto start =
        game::flight_start(game::StartPlace::kStand, f16, halden(), ground.frame(), ground).value();
    CHECK(start.state.on_ground);
    const auto place = ground.frame().position_to_local(start.state.position_ecef_m);
    CHECK_THAT(place.x, WithinAbs(280.0, 1e-3));
    CHECK_THAT(place.z, WithinAbs(-22.5, 1e-3));
    const auto nose = ground.frame().vector_to_local(start.state.ecef_from_body * glm::dvec3(0.0, 0.0, -1.0));
    CHECK_THAT(nose.x, WithinAbs(-1.0, 1e-3)); // To the taxiway, which is west.
}

TEST_CASE("The F-16 can taxi from the stand to the runway by the tower's directions", "[game][tower]") {
    const auto f16 = aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                                           "assets/aircraft/f16c/aircraft.cfg")
                         .value();
    const world::FlatAirfieldSurface ground({0.0, -2.6, 0.0}, {}, world::airport_layout(halden()));
    const auto start =
        game::flight_start(game::StartPlace::kStand, f16, halden(), ground.frame(), ground).value();
    auto flight = game::Flight::create(f16, start, ground.frame()).value();
    const auto pilot = [&] {
        const auto& state = flight.simulation().state();
        const glm::dvec3 place = ground.frame().position_to_local(state.position_ecef_m);
        const glm::dvec3 nose =
            ground.frame().vector_to_local(state.ecef_from_body * glm::dvec3(0.0, 0.0, -1.0));
        return TowerTraffic{{place.x, -place.z}, std::atan2(nose.x, -nose.z), 0.0, state.on_ground};
    };
    Tower tower(halden());
    REQUIRE((tower.call(pilot(), {}).clearance == Clearance::kTaxiToRunway));

    // A pilot who knows only the prompts: 8 m/s, 4 m/s near a turn, a quarter turn when told, then straight.
    double course = pilot().heading_rad;
    std::string prompt;
    double seconds = 0.0;
    for (; seconds < 600.0; seconds += 1.0 / 60.0) {
        const TowerTraffic now = pilot();
        REQUIRE(
            ground.sample(simulation::geodetic_from_ecef(flight.simulation().state().position_ecef_m)).kind ==
            simulation::SurfaceKind::kTaxiway);
        prompt = tower.taxi_prompt(now);
        if (prompt.starts_with("Stop")) {
            break;
        }
        const auto step = world::next_taxi_step(tower.route(), now.position_m);
        const double turn = step.then == TaxiStep::Then::kLeft ? -1.0 : 1.0;
        const double quarter = std::numbers::pi / 2.0;
        // Along the line of the present leg, which is a multiple of a quarter turn.
        course = std::round(now.heading_rad / quarter) * quarter;
        if (step.then != TaxiStep::Then::kArrive && step.distance_m < 12.0) {
            course += turn * quarter;
        }
        const double speed = glm::length(flight.simulation().state().velocity_ecef_m_s);
        const double wanted = step.distance_m < 80.0 ? 4.0 : 8.0;
        simulation::AircraftControls controls;
        controls.throttle = std::clamp((wanted - speed) * 0.1, 0.0, 0.3);
        controls.brake_left = controls.brake_right = std::clamp((speed - wanted - 0.5) * 0.3, 0.0, 1.0);
        controls.yaw =
            std::clamp(2.0 * std::remainder(course - now.heading_rad, 2.0 * std::numbers::pi), -1.0, 1.0);
        flight.step(controls, ground);
        REQUIRE_FALSE(flight.crash());
    }
    CAPTURE(seconds);
    CHECK(prompt == "Stop here and call the tower with <T>");
    CHECK((tower.call(pilot(), {}).clearance == Clearance::kTakeoff));
}

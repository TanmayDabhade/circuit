#include "aircraft/aircraft_definition.h"
#include "game/cockpit_displays.h"
#include "game/glass_displays.h"
#include "game/map_tablet.h"
#include "game/navigator.h"
#include "game/radar_circle.h"
#include "halden.h"
#include "world/airport_layout.h"
#include "world/approach_guidance.h"
#include "world/carrier.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <limits>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

using namespace circuit;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;
using game::Arrival;
using game::Navigator;

namespace {

constexpr double kFoot = 0.3048;

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction function =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    return function;
}

const world::Airfield& airfield(std::string_view ident) {
    return *std::ranges::find(terrain().airfields(), ident, &world::Airfield::ident);
}

const simulation::AircraftConfiguration& viper() {
    static const simulation::AircraftConfiguration loaded =
        aircraft::load_aircraft_configuration(std::filesystem::path(CIRCUIT_SOURCE_DIR) /
                                              "assets/aircraft/f16c/aircraft.cfg")
            .value();
    return loaded;
}

/// A point that turns with at most 30 degrees of bank and climbs or sinks with at most 10 degrees.
struct Point {
    const simulation::AircraftConfiguration* type = &viper();
    world::MapPositionKm position_km{0.0};
    double altitude_m = 0.0;
    double heading_rad = 0.0;
    double speed_m_s = 0.0;
    double gear = 0.0;
    bool on_ground = false;

    simulation::AircraftState state() const {
        simulation::AircraftState now;
        const auto place = world::geodetic_from_map(position_km, altitude_m + type->origin_height_m);
        now.position_ecef_m = simulation::ecef_from_geodetic(place);
        const simulation::LocalFrame frame(place);
        const glm::dvec3 ahead(std::sin(heading_rad), 0.0, -std::cos(heading_rad));
        now.velocity_ecef_m_s = frame.vector_to_ecef(ahead * speed_m_s);
        now.ecef_from_body =
            glm::conjugate(frame.local_from_ecef()) * glm::angleAxis(-heading_rad, glm::dvec3(0.0, 1.0, 0.0));
        now.gear_extension = gear;
        now.on_ground = on_ground;
        now.fuel_kg = 0.5 * type->fuel_capacity_kg;
        return now;
    }

    void fly(const Navigator& navigator, double seconds) {
        const game::RouteFollower* const route = navigator.route();
        double heading = heading_rad;
        double altitude = altitude_m;
        double speed = speed_m_s;
        if (route != nullptr && (!route->in_circuit() || navigator.to_ship())) {
            const glm::dvec2 way = route->route().points[route->next()].position_km - position_km;
            heading = std::atan2(way.x, -way.y);
            altitude = route->altitude_m(position_km);
            speed = route->next() >= route->route().arrival_begins && glm::length(way) < 18.0
                        ? navigator.guide().circuit_speed_m_s()
                        : 220.0;
        } else {
            const game::CircuitTarget aim = navigator.guide().target();
            heading = navigator.airfield().heading_rad + aim.heading_rad;
            altitude = navigator.airfield().elevation_m + aim.height_m;
            speed = aim.speed_m_s;
        }
        const double turn = 9.80665 * std::tan(glm::radians(30.0)) / std::max(speed_m_s, 30.0) * seconds;
        heading_rad += std::clamp(std::remainder(heading - heading_rad, 2.0 * std::numbers::pi), -turn, turn);
        const double climb = speed_m_s * std::sin(glm::radians(10.0)) * seconds;
        altitude_m += std::clamp(altitude - altitude_m, -climb, climb);
        speed_m_s += std::clamp(speed - speed_m_s, -2.5 * seconds, 2.5 * seconds);
        position_km +=
            speed_m_s * seconds / 1000.0 * glm::dvec2(std::sin(heading_rad), -std::cos(heading_rad));
    }
};

} // namespace

TEST_CASE("The pattern is the left-hand circuit, and a straight-in approach meets the glide path",
          "[game][route]") {
    for (const world::Airfield& field : terrain().airfields()) {
        CAPTURE(field.ident);
        const game::CircuitGuide circuit(viper(), field.length_m, field.heading_rad, field.elevation_m,
                                         game::circuit_side(terrain(), field));
        for (const double side_km : {-60.0, 60.0}) {
            const auto from = world::map_from_field(field, {side_km * 1000.0, 20'000.0});
            const game::Route route = game::plan_route(terrain(), field, Arrival::kPattern, circuit, from);
            REQUIRE(route.points.size() == 5);
            CHECK(route.points.front().name == "ENTRY");
            CHECK(route.points.back().name == "RWY");
            const double mirror = circuit.side() == game::CircuitSide::kRight ? -1.0 : 1.0;
            const auto place = [&](std::size_t i) {
                const auto at = world::field_from_map(field, route.points[i].position_km);
                return glm::dvec2(mirror * at.x, at.y);
            };
            CHECK_THAT(place(4).x, WithinAbs(0.0, 0.01));
            CHECK_THAT(place(4).y, WithinAbs(-field.length_m / 2.0, 0.01));
            const glm::dvec2 first = place(1) - place(0);
            if (place(0).x < 0.0) { // 45 degrees to the downwind leg, FAA AC 90-66C.
                CHECK_THAT(glm::degrees(std::atan2(first.x, -first.y)), WithinAbs(45.0, 0.01));
            } else { // Across the middle of the runway.
                CHECK_THAT(first.y, WithinAbs(0.0, 0.01));
            }
            if (mirror > 0.0) { // Hills are where the others would come from.
                CHECK((place(0).x < 0.0) == (side_km < 0.0));
            }
            for (std::size_t i = 3; i < 5; ++i) { // Base and final after turns to the same side.
                const glm::dvec2 in = place(i - 1) - place(i - 2);
                const glm::dvec2 out = place(i) - place(i - 1);
                CHECK(in.x * out.y - in.y * out.x > 0.0);
            }
            CHECK_THAT((route.points[1].altitude_m - field.elevation_m) / kFoot, WithinAbs(1500.0, 0.01));
        }
        const game::Route straight = game::plan_route(terrain(), field, Arrival::kStraightIn, circuit,
                                                      world::map_from_field(field, {0.0, -80'000.0}));
        REQUIRE(straight.points.size() == 3);
        const auto fix = world::field_from_map(field, straight.points[1].position_km);
        const double to_aim_m = -fix.y - field.length_m / 2.0 + world::ApproachGuidance::kAimPointM;
        CHECK_THAT(glm::degrees(std::atan2(straight.points[1].altitude_m - field.elevation_m, to_aim_m)),
                   WithinAbs(3.0, 1e-6));
        CHECK(straight.points[0].altitude_m == straight.points[1].altitude_m);
    }
}

TEST_CASE("The arrival that suits is suggested", "[game][route]") {
    const world::Airfield field = halden();
    const auto from = [&](double x_km, double y_km) {
        return game::suggested_arrival(field, world::map_from_field(field, {1000.0 * x_km, 1000.0 * y_km}));
    };
    CHECK(from(0.0, -50.0) == Arrival::kStraightIn);
    CHECK(from(30.0, -50.0) == Arrival::kStraightIn);
    CHECK(from(0.0, 50.0) == Arrival::kPattern);
    CHECK(from(-50.0, -10.0) == Arrival::kPattern);
    CHECK(from(0.0, -10.0) == Arrival::kPattern); // Too near to line up.
}

TEST_CASE("Whoever follows the route lands at every airfield from every side, clear of the ground",
          "[game][route]") {
    for (const world::Airfield& field : terrain().airfields()) {
        for (const double bearing_deg : {20.0, 110.0, 200.0, 290.0}) {
            for (const Arrival arrival : {Arrival::kPattern, Arrival::kStraightIn}) {
                CAPTURE(field.ident, bearing_deg, arrival == Arrival::kPattern);
                const double bearing = glm::radians(bearing_deg);
                Point now;
                now.position_km = field.centre_km + 60.0 * glm::dvec2(std::sin(bearing), -std::cos(bearing));
                now.altitude_m = 3000.0;
                now.speed_m_s = 220.0;
                now.heading_rad = bearing;
                Navigator navigator(terrain(), *now.type, airfield("BHAL"));
                navigator.set_destination(field, arrival, now.state());
                CHECK(navigator.airfield().ident == field.ident);
                double least_m = std::numeric_limits<double>::infinity();
                bool landed = false;
                for (int i = 0; i < 8000 && !landed; ++i) {
                    now.fly(navigator, 0.25);
                    navigator.update(now.state());
                    REQUIRE(navigator.route() != nullptr);
                    const auto at = world::field_from_map(field, now.position_km);
                    const double above_m = now.altitude_m - terrain().at(now.position_km).height_m;
                    if (navigator.guide().leg() != game::CircuitGuide::Leg::kFinal) {
                        least_m = std::min(least_m, above_m);
                    }
                    landed = navigator.route()->in_circuit() &&
                             navigator.guide().leg() == game::CircuitGuide::Leg::kFinal &&
                             at.y > -field.length_m / 2.0;
                    if (landed) {
                        CHECK(navigator.route()->route().points[navigator.route()->next()].name == "RWY");
                        // Over the threshold the path is 300 m * tan 3 deg = 15.7 m high.
                        CHECK_THAT(now.altitude_m - field.elevation_m, WithinAbs(15.7, 2.0));
                        CHECK_THAT(at.x, WithinAbs(0.0, field.runway_width_m() / 2.0));
                    }
                }
                CHECK(landed);
                CHECK(least_m > 500.0 * kFoot);
            }
        }
    }
}

TEST_CASE("A flight to another airfield goes from tower to tower", "[game][route]") {
    Point now;
    now.position_km = world::map_from_field(airfield("BHAL"), {0.0, -1400.0});
    now.altitude_m = airfield("BHAL").elevation_m;
    now.heading_rad = airfield("BHAL").heading_rad;
    now.gear = 1.0;
    now.on_ground = true;
    Navigator navigator(terrain(), *now.type, airfield("BHAL"));
    navigator.update(now.state());
    CHECK(navigator.route() == nullptr);

    navigator.set_destination(airfield("BSTR"), std::nullopt, now.state());
    REQUIRE(navigator.route() != nullptr);
    CHECK(navigator.route()->route().points.front().name == "DEP");
    // The place of docs/reference/GAMEPLAY.md: 5 km past the end, 3,000 ft above the field.
    const game::RoutePoint departure = navigator.route()->route().points.front();
    CHECK_THAT(world::field_from_map(airfield("BHAL"), departure.position_km).y, WithinAbs(6500.0, 0.01));
    CHECK_THAT((departure.altitude_m - 45.0) / kFoot, WithinAbs(3000.0, 0.01));
    navigator.update(now.state());
    CHECK(navigator.airfield().ident == "BHAL"); // Its tower gives the takeoff clearance.
    CHECK_THAT(navigator.advice(now.state()), ContainsSubstring("Take off"));

    now.on_ground = false;
    now.altitude_m += 30.0;
    now.speed_m_s = 90.0;
    navigator.update(now.state());
    CHECK(navigator.airfield().ident == "BSTR");
    CHECK_THAT(navigator.advice(now.state()), ContainsSubstring("Raise the gear"));
    now.gear = 0.0;
    CHECK_THAT(navigator.advice(now.state()), ContainsSubstring("BSTR via DEP: heading 090"));
    CHECK_THAT(navigator.advice(now.state()), ContainsSubstring("climb to"));
    std::vector<std::string> names;
    for (int i = 0; i < 8000 && navigator.guide().leg() != game::CircuitGuide::Leg::kFinal; ++i) {
        now.fly(navigator, 0.25);
        navigator.update(now.state());
        const std::string name(navigator.route()->route().points[navigator.route()->next()].name);
        if (names.empty() || names.back() != name) {
            names.push_back(name);
        }
    }
    CHECK(names == std::vector<std::string>{"DEP", "ENTRY", "DOWNWIND", "BASE", "FINAL", "RWY"});
    now.on_ground = true;
    now.speed_m_s = 0.0;
    navigator.update(now.state());
    navigator.update(now.state());
    CHECK(navigator.route() == nullptr); // Arrived.
    CHECK(navigator.airfield().ident == "BSTR");
    navigator.restart(now.state());
    CHECK(navigator.airfield().ident == "BHAL");
}

TEST_CASE("The player's own points are flown by in their order, clear of the ground", "[game][route]") {
    const world::Airfield& start = airfield("BHAL");
    const world::Airfield& goal = airfield("BSTR");
    Navigator navigator(terrain(), viper(), start);
    Point point;
    point.position_km = start.centre_km;
    point.altitude_m = start.elevation_m;
    point.heading_rad = start.heading_rad;
    point.on_ground = true;
    CHECK_FALSE(navigator.add_point(start.centre_km, point.state())); // There is no destination.
    navigator.set_destination(goal, std::nullopt, point.state());
    const std::vector<world::MapPositionKm> places{start.centre_km + glm::dvec2(-60.0, -20.0),
                                                   start.centre_km + glm::dvec2(-50.0, 50.0),
                                                   start.centre_km + glm::dvec2(20.0, 80.0)};
    for (const auto& place : places) {
        REQUIRE(navigator.add_point(place, point.state()));
    }
    CHECK_FALSE(navigator.add_point({-1.0, 10.0}, point.state())); // Off the map.
    const game::Route planned = navigator.route()->route();
    REQUIRE(planned.arrival_begins == 4);
    CHECK(planned.points[0].name == "DEP");
    for (std::size_t i = 0; i < places.size(); ++i) {
        CHECK(planned.points[i + 1].name == game::kOwnPointNames.at(i));
        CHECK(planned.points[i + 1].position_km == places[i]);
    }
    // Another arrival keeps the points, another airfield does not.
    navigator.set_destination(goal, Arrival::kStraightIn, point.state());
    CHECK(navigator.route()->route().arrival_begins == 4);

    point.on_ground = false;
    point.altitude_m += 300.0;
    point.speed_m_s = 150.0;
    std::vector<double> nearest_km(places.size(), 1e9);
    std::size_t flown_by = 0;
    double least_clearance_m = 1e9;
    constexpr double kStep = 0.25;
    double seconds = 0.0;
    for (; seconds < 7200.0 && !navigator.route()->in_circuit(); seconds += kStep) {
        point.fly(navigator, kStep);
        navigator.update(point.state());
        REQUIRE(navigator.route() != nullptr);
        for (std::size_t i = 0; i < places.size(); ++i) {
            nearest_km[i] = std::min(nearest_km[i], glm::distance(point.position_km, places[i]));
        }
        if (flown_by < places.size() && nearest_km[flown_by] < 6.0) { // The widest turn begins there.
            ++flown_by;
        }
        if (seconds > 60.0) {
            least_clearance_m =
                std::min(least_clearance_m, point.altitude_m - terrain().at(point.position_km).height_m);
        }
    }
    CHECK(seconds < 7200.0);
    CHECK(flown_by == places.size());
    CHECK(least_clearance_m > 300.0); // 1,000 ft, the least above hills that a descent is planned with.
    CHECK_FALSE(navigator.remove_point(point.state())); // None is ahead.

    // From the start again all of them are ahead, and the last goes first.
    point = {};
    point.position_km = start.centre_km;
    point.altitude_m = start.elevation_m;
    point.on_ground = true;
    navigator.restart(point.state());
    CHECK(navigator.route()->route().arrival_begins == 4);
    CHECK(navigator.remove_point(point.state()));
    CHECK(navigator.route()->route().arrival_begins == 3);
    CHECK(navigator.route()->route().points[2].name == "WP2");
    while (navigator.add_point(places[0], point.state())) {
    }
    CHECK(navigator.route()->route().arrival_begins == 1 + game::kOwnPointNames.size());
    navigator.set_destination(airfield("BHAL"), std::nullopt, point.state());
    CHECK(navigator.route()->route().own_begin == navigator.route()->route().arrival_begins);
    // With a point on the way, a flight back to the same airfield is more than its circuit.
    REQUIRE(navigator.add_point(places[1], point.state()));
    CHECK_FALSE(navigator.route()->in_circuit());
    CHECK(navigator.route()->route().points[1].position_km == places[1]);
}

TEST_CASE("A route leads to the ship from behind and down its glide slope", "[game][route][carrier]") {
    const auto track = world::CarrierTrack::off_sterling();
    const world::Airfield& start = airfield("BSTR");
    Navigator navigator(terrain(), viper(), start);
    Point point;
    point.position_km = start.centre_km;
    point.altitude_m = start.elevation_m + 300.0;
    point.heading_rad = start.heading_rad;
    point.speed_m_s = 150.0;
    navigator.move_ship(track.pose(0.0).landing_area());
    navigator.set_ship_destination(point.state());
    REQUIRE(navigator.to_ship());
    CHECK(navigator.route()->route().destination == game::kShipIdent);

    constexpr double kStep = 0.25;
    double seconds = 0.0;
    std::vector<std::string_view> names;
    glm::dvec3 from_ship_m(1e9);
    for (; seconds < 3600.0 && glm::length(from_ship_m) > 300.0; seconds += kStep) {
        const world::FieldFrame landing = track.pose(seconds).landing_area();
        navigator.move_ship(landing);
        point.fly(navigator, kStep);
        navigator.update(point.state());
        REQUIRE(navigator.route() != nullptr);
        from_ship_m = landing.position_to_local(point.state().position_ecef_m);
        const auto& route = navigator.route()->route();
        if (const auto name = route.points[navigator.route()->next()].name;
            names.empty() || names.back() != name) {
            names.push_back(name);
        }
        if (names.back() == "SHIP" && glm::length(from_ship_m) > 1000.0) {
            // Behind it, within the 20 degrees where its needles are received.
            CHECK(from_ship_m.z > 0.0);
            CHECK(std::abs(from_ship_m.x) < std::tan(glm::radians(20.0)) * from_ship_m.z);
        }
    }
    CHECK(seconds < 3600.0);
    CHECK(names == std::vector<std::string_view>{"IAF", "FAF", "SHIP"});
    CHECK_THAT(navigator.advice(point.state()), ContainsSubstring("hook J down"));

    // 1,200 ft until 3 NM, as in CV NATOPS.
    const auto& points = navigator.route()->route().points;
    CHECK_THAT(points[1].altitude_m / kFoot, WithinAbs(1200.0, 0.01));
    CHECK_THAT(glm::distance(points[1].position_km, points[2].position_km) / 1.852, WithinAbs(3.0, 0.1));

    // Flying past it leads round again.
    for (int i = 0; i < 400; ++i) {
        point.position_km += 0.05 * glm::dvec2(std::sin(point.heading_rad), -std::cos(point.heading_rad));
        navigator.update(point.state());
    }
    CHECK_FALSE(navigator.route()->in_circuit());
    // Standing on deck ends it.
    Point deck;
    deck.on_ground = true;
    const auto place = simulation::geodetic_from_ecef(track.pose(seconds).deck_to_ecef({0.0, 100.0}));
    deck.position_km = world::map_from_geodetic(place);
    deck.altitude_m = place.height_m;
    deck.speed_m_s = world::carrier::kSpeedM_s;
    navigator.update(deck.state());
    CHECK(navigator.route() == nullptr);
    CHECK(navigator.airfield().ident == "BSTR");
}

TEST_CASE("Points and the ship are chosen on the tablet", "[map][route][carrier]") {
    constexpr glm::uvec2 kWindow{1280, 800};
    game::MapTablet tablet(terrain(), halden());
    input::InputState input;
    tablet.toggle();
    game::Ownship own;
    own.position_km = halden().centre_km;
    const glm::dvec2 ship_off_km(-20.0, 10.0);
    game::MapContact ship{.callsign = "CVN", .position_km = own.position_km + ship_off_km};
    ship.ship = true;
    tablet.show(own, {ship});
    const auto part = tablet.chart(kWindow);
    REQUIRE(part);
    const float capital = static_cast<float>(part->image.width) / 34.0F;
    const auto frame = [&](glm::vec2 at, bool down) {
        input.set_pointer(at);
        input.set_orbit_button(down);
        tablet.update(input, kWindow);
        input.begin_frame();
    };
    const auto click = [&](glm::vec2 at) {
        frame(at, true);
        frame(at, false);
    };
    const glm::vec2 left_bottom(part->left_top_px.x,
                                part->left_top_px.y + static_cast<int>(part->image.height));
    const glm::vec2 first_row = left_bottom + glm::vec2(3.0F, -11.4F) * capital;
    const glm::vec2 second_row = first_row - glm::vec2(0.0F, 2.7F * capital);
    const auto symbols = tablet.symbols(kWindow);
    const glm::vec2 middle =
        glm::vec2(symbols[0].left_top_px) + static_cast<float>(symbols[0].image.width) / 2.0F;
    const double px_per_km = 32.6 * capital / 120.0;

    const glm::vec2 ship_px = middle + glm::vec2(ship_off_km * px_per_km);
    click(ship_px); // Not for an aircraft without a hook.
    click(first_row);
    auto choice = tablet.take_choice();
    REQUIRE(choice);
    CHECK_FALSE(choice->ship);
    tablet.offer_ship(true);
    click(ship_px);
    click(first_row);
    choice = tablet.take_choice();
    REQUIRE(choice);
    CHECK(choice->ship);
    CHECK_FALSE(choice->airfield);

    click(second_row); // Nothing to add points to.
    CHECK_FALSE(tablet.take_point_choice());
    const world::Airfield& field = airfield("BSTR");
    const game::CircuitGuide circuit(viper(), field.length_m, field.heading_rad, field.elevation_m);
    const std::vector<game::RoutePoint> points{
        {game::kOwnPointNames[0], own.position_km + glm::dvec2(30.0), 0.0}};
    const game::RouteFollower route(
        game::plan_route(terrain(), field, Arrival::kPattern, circuit, own.position_km, nullptr, points));
    tablet.show_route(&route);
    click(second_row);
    const glm::vec2 chosen = middle + glm::vec2(60.0F, -60.0F);
    click(chosen);
    auto point = tablet.take_point_choice();
    REQUIRE(point);
    REQUIRE(point->add);
    // A pixel is a quarter of a kilometre there.
    const glm::dvec2 wanted = own.position_km + glm::dvec2(60.0, -60.0) / px_per_km;
    CHECK_THAT(point->add->x, WithinAbs(wanted.x, 1.5 / px_per_km));
    CHECK_THAT(point->add->y, WithinAbs(wanted.y, 1.5 / px_per_km));
    // Dragging moves the chart as ever.
    frame(chosen, true);
    input.add_mouse_motion({40.0F, 0.0F});
    frame(chosen + glm::vec2(40.0F, 0.0F), true);
    frame(chosen + glm::vec2(40.0F, 0.0F), false);
    CHECK_FALSE(tablet.take_point_choice());
    // The last one goes again.
    click(second_row + glm::vec2(10.0F * capital, 0.0F));
    point = tablet.take_point_choice();
    REQUIRE(point);
    CHECK_FALSE(point->add);
}

TEST_CASE("A missed straight-in approach is followed by a circuit", "[game][route]") {
    Point now;
    const world::Airfield& field = airfield("BEAS");
    now.position_km = world::map_from_field(field, {0.0, -40'000.0});
    now.altitude_m = 1500.0;
    now.heading_rad = field.heading_rad;
    now.speed_m_s = 200.0;
    Navigator navigator(terrain(), *now.type, airfield("BHAL"));
    navigator.set_destination(field, std::nullopt, now.state());
    REQUIRE(navigator.route()->route().arrival == Arrival::kStraightIn);
    for (int i = 0; i < 4000 && navigator.route()->route().arrival == Arrival::kStraightIn; ++i) {
        now.fly(navigator, 0.25);
        now.altitude_m = std::max(now.altitude_m, field.elevation_m + 60.0);
        navigator.update(now.state());
    }
    CHECK(navigator.route()->route().arrival == Arrival::kPattern);
    CHECK(navigator.route()->in_circuit());
    CHECK(navigator.route()->route().points[navigator.route()->next()].name == "DOWNWIND");

    navigator.clear_destination();
    CHECK(navigator.route() == nullptr);
    CHECK(navigator.airfield().ident == "BHAL");
}

TEST_CASE("The tablet offers the chosen airfield as destination", "[map][route]") {
    constexpr glm::uvec2 kWindow{1280, 800};
    game::MapTablet tablet(terrain(), halden());
    input::InputState input;
    tablet.toggle();
    const auto part = tablet.chart(kWindow);
    REQUIRE(part);
    // Clicks along the row above the scale.
    const auto click_row = [&] {
        std::vector<game::DestinationChoice> choices;
        const float capital = static_cast<float>(part->image.width) / 34.0F;
        const float y = static_cast<float>(part->left_top_px.y + static_cast<int>(part->image.height)) -
                        (7.4F + 4.0F) * capital;
        for (float x = 2.0F; x < 30.0F; x += 9.5F) {
            input.set_pointer({static_cast<float>(part->left_top_px.x) + x * capital, y});
            input.set_orbit_button(true);
            tablet.update(input, kWindow);
            input.begin_frame();
            input.set_orbit_button(false);
            tablet.update(input, kWindow);
            input.begin_frame();
            if (const auto choice = tablet.take_choice()) {
                choices.push_back(*choice);
            }
        }
        return choices;
    };
    const auto offered = click_row();
    REQUIRE(!offered.empty());
    REQUIRE(offered.front().airfield);
    CHECK(terrain().airfields().at(*offered.front().airfield).ident == "BHAL");
    CHECK_FALSE(offered.front().arrival);

    const world::Airfield& field = airfield("BHAL");
    const game::CircuitGuide circuit(viper(), field.length_m, field.heading_rad, field.elevation_m);
    game::RouteFollower route(game::plan_route(terrain(), field, Arrival::kPattern, circuit,
                                               field.centre_km + glm::dvec2(30.0, 30.0)));
    tablet.show_route(&route);
    CHECK(tablet.chart(kWindow)); // The route is drawn.
    CHECK_FALSE(tablet.chart(kWindow));
    const auto choices = click_row();
    REQUIRE(choices.size() == 3);
    CHECK(choices[0].arrival == Arrival::kPattern);
    CHECK(choices[1].arrival == Arrival::kStraightIn);
    CHECK_FALSE(choices[2].airfield);
}

TEST_CASE("The round map has the nose up and its range at the rose", "[map][route]") {
    constexpr glm::uvec2 kWindow{1280, 800}; // Capitals of 16 pixels.
    game::RadarCircle radar;
    radar.own.position_km = halden().centre_km;
    radar.own.heading_rad = glm::radians(90.0);
    radar.range_nm = 20.0;
    const auto middle = game::radar_px(radar, radar.own.position_km, kWindow);
    const auto east = game::radar_px(radar, radar.own.position_km + glm::dvec2(37.04, 0.0), kWindow);
    CHECK_THAT(east.x - middle.x, WithinAbs(0.0, 0.01));
    CHECK_THAT(middle.y - east.y, WithinAbs(7.2 * 16.0, 0.01));
    const auto south = game::radar_px(radar, radar.own.position_km + glm::dvec2(0.0, 18.52), kWindow);
    CHECK_THAT(south.x - middle.x, WithinAbs(3.6 * 16.0, 0.01));

    // A friend appears where that is, one out of range at the rose, and airfields are marked.
    const auto differing = [&](const core::Image& a, const core::Image& b, glm::vec2 at) {
        int count = 0;
        for (int y = -6; y <= 6; ++y) {
            for (int x = -6; x <= 6; ++x) {
                const std::size_t i = 4 * (static_cast<std::size_t>(at.y + static_cast<float>(y)) * a.width +
                                           static_cast<std::size_t>(at.x + static_cast<float>(x)));
                count += a.rgba.at(i) != b.rgba.at(i) || a.rgba.at(i + 2) != b.rgba.at(i + 2) ? 1 : 0;
            }
        }
        return count;
    };
    const core::Image glass = game::radar_glass(kWindow);
    const core::Image alone = game::radar_image(radar, glass, kWindow);
    const std::vector<game::MapContact> contacts{
        {"GOOSE", radar.own.position_km + glm::dvec2(0.0, 18.52), 0.0, 5000.0, game::Side::kBlue},
        {"FAR", radar.own.position_km + glm::dvec2(-300.0, 0.0), 0.0, 5000.0, game::Side::kBlue}};
    radar.contacts = contacts;
    const core::Image with_friends = game::radar_image(radar, glass, kWindow);
    CHECK(differing(alone, with_friends, south) > 20);
    CHECK(differing(alone, with_friends, middle + glm::vec2(0.0F, 7.5F * 16.0F)) > 10);

    double range = 20.0;
    std::vector<double> ranges;
    for (int i = 0; i < 6; ++i) {
        ranges.push_back(range = game::next_radar_range(range));
    }
    CHECK(ranges == std::vector<double>{40.0, 80.0, 0.0, 5.0, 10.0, 20.0});
}

TEST_CASE("The displays lead to the next point of the route", "[cockpit][route]") {
    game::CockpitReadings readings;
    CHECK_FALSE(game::steering(readings));
    readings.runway = game::RunwaySight{};
    readings.runway->bearing_rad = 1.0;
    readings.runway->distance_m = 9000.0;
    CHECK(game::steering(readings)->name == "RUNWAY");
    const core::Image viper_before = game::cockpit_displays(readings, 12.0);
    readings.route = {{"ENTRY", 0.5, 15'000.0, 1800.0}, {"DOWNWIND", 0.3, 19'000.0, 1600.0}};
    readings.next_point = 1;
    CHECK(game::steering(readings)->name == "DOWNWIND");
    CHECK(game::cockpit_displays(readings, 12.0).rgba != viper_before.rgba);
}

TEST_CASE("A line is cut off at a circle", "[text]") {
    const auto through = game::inside_circle({-10.0F, 3.0F}, {10.0F, 3.0F}, 5.0F);
    REQUIRE(through);
    CHECK_THAT(through->first.x, WithinAbs(-4.0, 1e-5)); // 3, 4, 5.
    CHECK_THAT(through->second.x, WithinAbs(4.0, 1e-5));
    CHECK_FALSE(game::inside_circle({-10.0F, 6.0F}, {10.0F, 6.0F}, 5.0F));
    CHECK_FALSE(game::inside_circle({6.0F, 0.0F}, {10.0F, 0.0F}, 5.0F));
    const auto inside = game::inside_circle({0.0F, 0.0F}, {1.0F, 0.0F}, 5.0F);
    REQUIRE(inside);
    CHECK(inside->second == glm::vec2(1.0F, 0.0F));
}

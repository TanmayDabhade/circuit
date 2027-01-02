#include "game/navigator.h"

#include "game/flight_start.h"
#include "simulation/geodesy.h"
#include "simulation/propulsion.h"
#include "world/airport_layout.h"
#include "world/carrier.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/geometric.hpp>
#include <span>
#include <utility>
#include <vector>

namespace circuit::game {
namespace {

/// Higher than any bounce.
constexpr double kAirborneM = 15.0;

CircuitGuide guide_of(const world::TerrainFunction& world, const simulation::AircraftConfiguration& aircraft,
                      const world::Airfield& airfield) {
    return {aircraft, airfield.length_m, airfield.heading_rad, airfield.elevation_m,
            circuit_side(world, airfield)};
}

world::MapPositionKm map_position(const simulation::AircraftState& state) {
    return world::map_from_geodetic(simulation::geodetic_from_ecef(state.position_ecef_m));
}

/// Far enough for the line of approach to be off by less than its own length.
constexpr double kShipSailedM = 500.0;

} // namespace

Navigator::Navigator(const world::TerrainFunction& world, const simulation::AircraftConfiguration& aircraft,
                     const world::Airfield& start)
    : world_(&world), aircraft_(aircraft), start_(start), base_(start), airfield_(start),
      field_(field_frame(start)), guide_(guide_of(world, aircraft, start)), tower_(start) {}

void Navigator::move_to(const world::Airfield& airfield) {
    airfield_ = airfield;
    field_ = field_frame(airfield);
    guide_ = guide_of(*world_, aircraft_, airfield);
    tower_ = Tower(airfield);
}

Route Navigator::planned(const Trip& trip, const simulation::AircraftState& state,
                         const world::MapPositionKm& from_km) const {
    const world::Airfield* const departure = trip.departure ? &*trip.departure : nullptr;
    const auto own = std::span(trip.own).subspan(trip.own_passed);
    if (trip.to_ship && ship_) {
        return plan_ship_route(*world_, *ship_, from_km, departure, own);
    }
    CircuitGuide circuit = guide_of(*world_, aircraft_, trip.destination);
    circuit.update({.mass_kg = simulation::mass_kg(aircraft_, state)}); // For its sizes.
    return plan_route(*world_, trip.destination, trip.arrival, circuit, from_km, departure, own);
}

void Navigator::plan(Trip& trip, const simulation::AircraftState& state) {
    const Route& before = trip.route.route();
    if (trip.route.next() > before.own_begin) {
        trip.own_passed += std::min(trip.route.next(), before.arrival_begins) - before.own_begin;
    }
    trip.planned_mass_kg = simulation::mass_kg(aircraft_, state);
    trip.planned_ship_ecef_m = ship_ ? ship_->position_to_ecef(glm::dvec3(0.0)) : glm::dvec3(0.0);
    trip.route = RouteFollower(planned(trip, state, map_position(state)));
    if (!trip.to_ship && !state.on_ground && airfield_.ident != trip.destination.ident) {
        move_to(trip.destination);
    }
}

void Navigator::begin(Trip& trip, const simulation::AircraftState& state) {
    constexpr double kAtAirfieldM = 10'000.0;
    trip.departure.reset();
    if (state.on_ground && glm::length(field_.position_to_local(state.position_ecef_m)) < kAtAirfieldM) {
        trip.departure = airfield_;
    }
    const auto& departure = trip.departure;
    const bool last_ahead = trip.own.size() > trip.own_passed;
    const world::MapPositionKm from = last_ahead  ? trip.own.back().position_km
                                      : departure ? departure->centre_km
                                                  : map_position(state);
    const bool same_field = !last_ahead && departure && departure->ident == trip.destination.ident;
    trip.arrival =
        same_field ? Arrival::kPattern : trip.wanted.value_or(suggested_arrival(trip.destination, from));
    plan(trip, state);
}

void Navigator::set_destination(const world::Airfield& destination, std::optional<Arrival> arrival,
                                const simulation::AircraftState& state) {
    Trip trip;
    if (trip_ && !trip_->to_ship && trip_->destination.ident == destination.ident) {
        trip = *trip_; // Only another arrival: the points stay.
    }
    trip.destination = destination;
    trip.wanted = arrival;
    begin(trip, state);
    trip_ = std::move(trip);
}

void Navigator::set_ship_destination(const simulation::AircraftState& state) {
    if (!ship_) {
        return;
    }
    clear_destination();
    Trip trip;
    trip.to_ship = true;
    begin(trip, state);
    trip_ = std::move(trip);
}

bool Navigator::add_point(const world::MapPositionKm& position_km, const simulation::AircraftState& state) {
    const bool on_map = position_km.x >= 0.0 && position_km.y >= 0.0 &&
                        position_km.x <= world::kMapSizeKm.x && position_km.y <= world::kMapSizeKm.y;
    if (!trip_ || !on_map || trip_->own.size() >= kOwnPointNames.size()) {
        return false;
    }
    trip_->own.push_back({kOwnPointNames.at(trip_->own.size()), position_km, 0.0});
    begin(*trip_, state);
    return true;
}

bool Navigator::remove_point(const simulation::AircraftState& state) {
    if (!trip_) {
        return false;
    }
    const Route& route = trip_->route.route();
    const std::size_t first = std::max(route.own_begin, trip_->route.next());
    if (first >= route.arrival_begins) {
        return false;
    }
    trip_->own.pop_back();
    begin(*trip_, state);
    return true;
}

void Navigator::clear_destination() {
    trip_.reset();
    if (airfield_.ident != base_.ident) {
        move_to(base_);
    }
}

void Navigator::restart(const simulation::AircraftState& state) {
    base_ = start_;
    move_to(start_);
    if (auto& trip = trip_) {
        trip->route = RouteFollower{Route{}};
        trip->own_passed = 0;
        trip->flown = false;
        begin(*trip, state);
    }
}

TowerTraffic Navigator::as_traffic(const simulation::AircraftState& state) const {
    const glm::dvec3 local_m = field_.position_to_local(state.position_ecef_m);
    const glm::dvec3 nose = field_.vector_to_local(state.ecef_from_body * glm::dvec3(0.0, 0.0, -1.0));
    // Not local_m.y: 10 km away, the ground has dropped 8 m below the plane of the field.
    const double altitude_m = simulation::geodetic_from_ecef(state.position_ecef_m).height_m;
    return {{local_m.x, -local_m.z},
            std::atan2(nose.x, -nose.z),
            altitude_m - airfield_.elevation_m - aircraft_.origin_height_m,
            state.on_ground};
}

CircuitPosition Navigator::in_circuit(const simulation::AircraftState& state) const {
    const TowerTraffic pilot = as_traffic(state);
    return {pilot.position_m,     pilot.height_m,  glm::length(state.velocity_ecef_m_s),
            state.gear_extension, state.on_ground, simulation::mass_kg(aircraft_, state)};
}

void Navigator::update(const simulation::AircraftState& state) {
    guide_.update(in_circuit(state));
    tower_.observe(as_traffic(state));
    if (auto& trip = trip_; trip && trip->to_ship) {
        if (follow_to_ship(*trip, state)) {
            trip.reset();
        }
    } else if (trip && follow(*trip, state)) {
        base_ = airfield_;
        trip.reset();
    }
}

bool Navigator::follow_to_ship(Trip& trip, const simulation::AircraftState& state) {
    const auto& ship = ship_;
    if (!ship) {
        return false;
    }
    const glm::dvec3 from_ship_m = ship->position_to_local(state.position_ecef_m);
    if (state.on_ground) {
        constexpr double kStoppedM_s = 30.0; // The ship itself sails at 13.
        return trip.flown && glm::length(from_ship_m) < world::carrier::kLengthM &&
               glm::length(state.velocity_ecef_m_s) < kStoppedM_s;
    }
    trip.flown = true;
    const glm::dvec3 ship_ecef_m = ship->position_to_ecef(glm::dvec3(0.0));
    constexpr double kMissedM = 3'000.0; // Ahead of the ship.
    if (trip.route.off_track(map_position(state)) || (trip.route.in_circuit() && from_ship_m.z < -kMissedM)) {
        trip.departure.reset();
        plan(trip, state);
    } else if (glm::distance(ship_ecef_m, trip.planned_ship_ecef_m) > kShipSailedM) {
        trip.planned_ship_ecef_m = ship_ecef_m;
        trip.route.resize(planned(trip, state, trip.route.route().from_km));
    }
    trip.route.update(map_position(state), glm::length(state.velocity_ecef_m_s));
    if (trip.route.in_circuit()) {
        // Down the glide slope from where that meets the level part.
        const Route& route = trip.route.route();
        const world::MapPositionKm ship_km = route.points.back().position_km;
        const std::size_t level_until = route.points.size() - 2;
        const bool descending = glm::distance(map_position(state), ship_km) <
                                glm::distance(route.points[level_until].position_km, ship_km);
        trip.route.head_for(descending ? level_until + 1 : level_until);
    }
    return false;
}

bool Navigator::follow(Trip& trip, const simulation::AircraftState& state) {
    if (state.on_ground) {
        return trip.flown && airfield_.ident == trip.destination.ident &&
               guide_.leg() == CircuitGuide::Leg::kDone;
    }
    trip.flown = true;
    if (airfield_.ident != trip.destination.ident) {
        if (as_traffic(state).height_m < kAirborneM) {
            return false;
        }
        move_to(trip.destination);
        guide_.update(in_circuit(state));
        tower_.observe(as_traffic(state));
    }
    if (!trip.route.in_circuit()) {
        constexpr double kLighter = 0.97;
        if (trip.route.off_track(map_position(state))) {
            trip.departure.reset();
            plan(trip, state);
        } else if (const double mass_kg = simulation::mass_kg(aircraft_, state);
                   mass_kg < kLighter * trip.planned_mass_kg) {
            trip.planned_mass_kg = mass_kg;
            trip.route.resize(planned(trip, state, trip.route.route().from_km));
        }
        if (!trip.route.update(map_position(state), glm::length(state.velocity_ecef_m_s))) {
            return false;
        }
        if (trip.arrival == Arrival::kStraightIn) {
            const Route& route = trip.route.route();
            guide_.join(CircuitGuide::Leg::kFinal,
                        route.points[route.circuit_begins].altitude_m - airfield_.elevation_m);
        } else {
            guide_.join(CircuitGuide::Leg::kDownwind);
        }
    } else if (trip.arrival == Arrival::kStraightIn && guide_.leg() == CircuitGuide::Leg::kClimb) {
        // Went around: the next try is a circuit.
        trip.arrival = Arrival::kPattern;
        trip.wanted = trip.arrival;
        trip.departure = airfield_;
        plan(trip, state);
    }
    trip.route.update(guide_);
    return false;
}

std::string Navigator::advice(const simulation::AircraftState& state) const {
    const TowerTraffic pilot = as_traffic(state);
    const bool off_runway = std::abs(pilot.position_m.x) > airfield_.runway_width_m() / 2.0;
    if (pilot.on_ground &&
        (off_runway || !tower_.route().points.empty() || guide_.leg() == CircuitGuide::Leg::kDone)) {
        return tower_.taxi_prompt(pilot);
    }
    const auto& trip = trip_;
    if (const auto& ship = ship_;
        ship && trip && !pilot.on_ground && trip->to_ship && trip->route.in_circuit()) {
        return std::format("Ship {:.1f} NM ahead: gear G and hook J down, then follow the needles",
                           glm::length(ship->position_to_local(state.position_ecef_m)) / 1852.0);
    }
    if (trip && !trip->route.in_circuit() && !pilot.on_ground &&
        (trip->to_ship || airfield_.ident == trip->destination.ident)) {
        if (aircraft_.retractable_gear && state.gear_extension > 0.0) {
            return "Raise the gear with G and keep climbing";
        }
        const simulation::GeodeticPosition at = simulation::geodetic_from_ecef(state.position_ecef_m);
        return trip->route.prompt(world::map_from_geodetic(at), at.height_m, guide_.circuit_speed_m_s());
    }
    return guide_.prompt();
}

TowerReply Navigator::call_tower(const simulation::AircraftState& state,
                                 std::span<const simulation::AircraftState> others) {
    std::vector<TowerTraffic> traffic;
    traffic.reserve(others.size());
    for (const simulation::AircraftState& other : others) {
        traffic.push_back(as_traffic(other));
    }
    return tower_.call(as_traffic(state), traffic);
}

RunwaySight Navigator::runway_sight(const simulation::AircraftState& state) const {
    const auto threshold = world::geodetic_from_map(
        world::map_from_field(airfield_, {0.0, -airfield_.length_m / 2.0}), airfield_.elevation_m);
    return game::runway_sight(state, threshold, airfield_.heading_rad, airfield_.length_m,
                              airfield_.runway_width_m());
}

void Navigator::show_route(const simulation::AircraftState& state, CockpitReadings& readings) const {
    readings.route.clear();
    const auto& trip = trip_;
    if (!trip) {
        return;
    }
    const world::MapPositionKm here = map_position(state);
    for (const RoutePoint& point : trip->route.route().points) {
        const glm::dvec2 way = point.position_km - here;
        readings.route.push_back(
            {point.name, std::atan2(way.x, -way.y), 1000.0 * glm::length(way), point.altitude_m / 0.3048});
    }
    readings.next_point = trip->route.next();
}

} // namespace circuit::game

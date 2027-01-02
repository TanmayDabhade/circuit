#include "game/navigator.h"

#include "game/flight_start.h"
#include "simulation/geodesy.h"
#include "simulation/propulsion.h"
#include "world/airport_layout.h"

#include <cmath>
#include <format>
#include <glm/geometric.hpp>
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
    CircuitGuide circuit = guide_of(*world_, aircraft_, trip.destination);
    circuit.update({.mass_kg = simulation::mass_kg(aircraft_, state)}); // For its sizes.
    return plan_route(*world_, trip.destination, trip.arrival, circuit, from_km,
                      trip.departure ? &*trip.departure : nullptr);
}

void Navigator::plan(Trip& trip, const simulation::AircraftState& state) {
    trip.planned_mass_kg = simulation::mass_kg(aircraft_, state);
    trip.route = RouteFollower(planned(trip, state, map_position(state)));
    if (!state.on_ground && airfield_.ident != trip.destination.ident) {
        move_to(trip.destination);
    }
}

void Navigator::set_destination(const world::Airfield& destination, std::optional<Arrival> arrival,
                                const simulation::AircraftState& state) {
    constexpr double kAtAirfieldM = 10'000.0;
    Trip trip;
    trip.destination = destination;
    if (state.on_ground && glm::length(field_.position_to_local(state.position_ecef_m)) < kAtAirfieldM) {
        trip.departure = airfield_;
    }
    const auto& departure = trip.departure;
    const world::MapPositionKm from = departure ? departure->centre_km : map_position(state);
    const bool same_field = departure && departure->ident == destination.ident;
    trip.arrival = same_field ? Arrival::kPattern : arrival.value_or(suggested_arrival(destination, from));
    plan(trip, state);
    trip_ = std::move(trip);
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
    if (const auto trip = trip_) {
        set_destination(trip->destination, trip->arrival, state);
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

glm::dvec3 Navigator::wind_ecef_m_s(const simulation::AircraftState& state) const {
    const simulation::GeodeticPosition at = simulation::geodetic_from_ecef(state.position_ecef_m);
    return simulation::LocalFrame(at).vector_to_ecef(wind_.mean_m_s(at.height_m - airfield_.elevation_m));
}

CircuitPosition Navigator::in_circuit(const simulation::AircraftState& state) const {
    const TowerTraffic pilot = as_traffic(state);
    const glm::dvec3 wind_m_s = field_.vector_to_local(wind_ecef_m_s(state));
    return {pilot.position_m,         pilot.height_m,  glm::length(state.velocity_ecef_m_s),
            state.gear_extension,     state.on_ground, simulation::mass_kg(aircraft_, state),
            {wind_m_s.x, -wind_m_s.z}};
}

void Navigator::update(const simulation::AircraftState& state) {
    guide_.update(in_circuit(state));
    tower_.observe(as_traffic(state));
    if (auto& trip = trip_; trip && follow(*trip, state)) {
        base_ = airfield_;
        trip.reset();
    }
}

bool Navigator::follow(Trip& trip, const simulation::AircraftState& state) {
    if (state.on_ground) {
        return airfield_.ident == trip.destination.ident && guide_.leg() == CircuitGuide::Leg::kDone;
    }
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
    if (const auto& trip = trip_;
        trip && !trip->route.in_circuit() && !pilot.on_ground && airfield_.ident == trip->destination.ident) {
        if (aircraft_.retractable_gear && state.gear_extension > 0.0) {
            return "Raise the gear with G and keep climbing";
        }
        const simulation::GeodeticPosition at = simulation::geodetic_from_ecef(state.position_ecef_m);
        const glm::dvec3 wind_m_s = wind_ecef_m_s(state);
        const glm::dvec3 local_m_s = simulation::LocalFrame(at).vector_to_local(wind_m_s);
        return trip->route.prompt(world::map_from_geodetic(at), at.height_m, guide_.circuit_speed_m_s(),
                                  {local_m_s.x, -local_m_s.z},
                                  glm::length(state.velocity_ecef_m_s - wind_m_s));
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
    TowerReply reply = tower_.call(as_traffic(state), traffic);
    if (reply.clearance == Clearance::kTakeoff || reply.clearance == Clearance::kLand) {
        reply.text = std::format("{}. {}", reply.text, wind_.report());
    }
    return reply;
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

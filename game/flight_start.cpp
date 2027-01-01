#include "game/flight_start.h"

#include "simulation/propulsion.h"
#include "simulation/rotation.h"
#include "simulation/standard_atmosphere.h"
#include "world/airport_layout.h"

#include <cmath>
#include <format>
#include <glm/geometric.hpp>

namespace circuit::game {
namespace {

/// From the runway's end to the aircraft: past the runway number.
constexpr double kPastRunwayEndM = 120.0;
constexpr glm::dvec3 kAirLocalM{0.0, 600.0, 6000.0};
/// Of the approach speed: fast enough to fly without flaps, slow enough to look around.
constexpr double kAirSpeedFactor = 1.7;

} // namespace

std::optional<StartPlace> start_from_name(std::string_view name) {
    for (const StartPlace place :
         {StartPlace::kRunway, StartPlace::kStand, StartPlace::kAir, StartPlace::kCarrier}) {
        if (name == name_of(place)) {
            return place;
        }
    }
    return std::nullopt;
}

std::string_view name_of(StartPlace start) {
    switch (start) {
    case StartPlace::kStand:
        return "stand";
    case StartPlace::kAir:
        return "air";
    case StartPlace::kCarrier:
        return "carrier";
    case StartPlace::kRunway:
        break;
    }
    return "runway";
}

world::FieldFrame field_frame(const world::Airfield& airport) {
    return {world::geodetic_from_map(airport.centre_km, airport.elevation_m), airport.heading_rad};
}

core::Result<FlightStart> flight_start(StartPlace place, const simulation::AircraftConfiguration& aircraft,
                                       const world::Airfield& airport, const world::FieldFrame& field,
                                       const simulation::SurfaceQuery& ground,
                                       const world::CarrierPose* carrier) {
    FlightStart start;
    if (place == StartPlace::kCarrier) {
        if (carrier == nullptr || !aircraft.launch_bar || !aircraft.ground_rig) {
            return core::Error{std::format("The {} cannot start from a catapult", aircraft.name)};
        }
        const world::carrier::CatapultTrack& track = world::carrier::catapults().front();
        const glm::dvec2 way = glm::normalize(track.to - track.from);
        // The nose wheel stands on the shuttle.
        const simulation::GroundRig& rig = *aircraft.ground_rig;
        const double nose_ahead_m = -(rig.centre_from_origin_body_m + rig.struts[0].arm_body_m).z;
        const auto position =
            simulation::geodetic_from_ecef(carrier->deck_to_ecef(track.from - way * nose_ahead_m));
        start.state = simulation::parked_state(
            aircraft, position, carrier->ship.heading_rad() + std::atan2(way.x, way.y), ground);
        return start;
    }
    start.parallel_m = world::parallel_runway_m(airport);
    if (place == StartPlace::kRunway) {
        const auto position = simulation::geodetic_from_ecef(
            field.position_to_ecef({0.0, 0.0, airport.length_m / 2.0 - kPastRunwayEndM}));
        start.state = simulation::parked_state(aircraft, position, field.heading_rad(), ground);
        return start;
    }
    if (place == StartPlace::kStand) {
        const world::AirportLayout layout = world::airport_layout(airport);
        const int stand = layout.stands[layout.stands.size() / 2];
        const world::FieldPositionM field_m = layout.nodes[static_cast<std::size_t>(stand)].position_m;
        const auto position =
            simulation::geodetic_from_ecef(field.position_to_ecef({field_m.x, 0.0, -field_m.y}));
        start.state = simulation::parked_state(aircraft, position,
                                               field.heading_rad() + layout.stand_heading_rad, ground);
        return start;
    }
    simulation::AircraftState& state = start.state;
    state.position_ecef_m = field.position_to_ecef(kAirLocalM);
    state.fuel_kg = aircraft.fuel_capacity_kg;
    state.gear_extension = aircraft.retractable_gear ? 0.0 : 1.0;
    const auto position = simulation::geodetic_from_ecef(state.position_ecef_m);
    const double speed_m_s = kAirSpeedFactor * aircraft.response.approach_m_s;
    const auto trim = simulation::level_trim(aircraft, simulation::standard_atmosphere(position.height_m),
                                             simulation::mass_kg(aircraft, state), speed_m_s,
                                             glm::length(state.position_ecef_m));
    if (!trim) {
        return core::Error{std::format("The {} cannot fly level at {:.0f} m/s", aircraft.name, speed_m_s)};
    }
    const simulation::LocalFrame here(position);
    state.velocity_ecef_m_s = here.vector_to_ecef(simulation::local_from_body(field.heading_rad(), 0.0, 0.0) *
                                                  glm::dvec3(0.0, 0.0, -speed_m_s));
    state.ecef_from_body =
        here.ecef_from_local() * simulation::local_from_body(field.heading_rad(), trim->alpha_rad, 0.0);
    state.angle_of_attack_rad = trim->alpha_rad;
    state.throttle = trim->throttle;
    start.levers.throttle = trim->throttle;
    start.levers.gear_down = false;
    return start;
}

} // namespace circuit::game

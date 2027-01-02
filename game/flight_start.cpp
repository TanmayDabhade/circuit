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
/// Between the pairs on the runway, and from its centreline. Our widest aircraft spans 13.6 m.
constexpr double kRunwayRowM = 45.0;
constexpr double kRunwaySideM = 11.0;
constexpr glm::dvec3 kAirStepM{60.0, 15.0, 60.0};
constexpr glm::dvec3 kAirLocalM{0.0, 600.0, 6000.0};
/// Of the approach speed: fast enough to fly without flaps, slow enough to look around.
constexpr double kAirSpeedFactor = 1.7;

/// Alone in front, then in pairs: how far back, and on which side.
struct Row {
    double number = 0.0;
    double side = 0.0;
};
Row row_of(std::size_t slot) {
    const std::size_t number = (slot + 1) / 2;
    return {static_cast<double>(number), slot == 0 ? 0.0 : slot % 2 == 1 ? 1.0 : -1.0};
}

} // namespace

std::optional<StartPlace> start_from_name(std::string_view name) {
    for (const StartPlace place : {StartPlace::kRunway, StartPlace::kStand, StartPlace::kCold,
                                   StartPlace::kAir, StartPlace::kCarrier}) {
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
    case StartPlace::kCold:
        return "cold";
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
                                       const world::CarrierPose* carrier, std::size_t slot) {
    if (place == StartPlace::kCold) {
        auto parked = flight_start(StartPlace::kStand, aircraft, airport, field, ground, carrier, slot);
        if (parked) {
            FlightStart cold = std::move(parked).value();
            cold.state.engine_speed = 0.0;
            cold.levers.engine_on = false;
            cold.levers.brake_left = 1.0;
            cold.levers.brake_right = 1.0;
            return cold;
        }
        return parked;
    }
    FlightStart start;
    if (place == StartPlace::kCarrier) {
        if (carrier == nullptr || !aircraft.launch_bar || !aircraft.ground_rig) {
            return core::Error{std::format("The {} cannot start from a catapult", aircraft.name)};
        }
        const auto catapults = world::carrier::catapults();
        const world::carrier::CatapultTrack& track = catapults[slot % catapults.size()];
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
    const Row row = row_of(slot);
    const world::AirportLayout layout =
        place == StartPlace::kStand ? world::airport_layout(airport) : world::AirportLayout{};
    if (place == StartPlace::kRunway || (place == StartPlace::kStand && slot >= layout.stands.size())) {
        const auto position = simulation::geodetic_from_ecef(
            field.position_to_ecef({row.side * kRunwaySideM, 0.0,
                                    airport.length_m / 2.0 - kPastRunwayEndM - row.number * kRunwayRowM}));
        start.state = simulation::parked_state(aircraft, position, field.heading_rad(), ground);
        return start;
    }
    if (place == StartPlace::kStand) {
        const int stand = layout.stands[(layout.stands.size() / 2 + slot) % layout.stands.size()];
        const world::FieldPositionM field_m = layout.nodes[static_cast<std::size_t>(stand)].position_m;
        const auto position =
            simulation::geodetic_from_ecef(field.position_to_ecef({field_m.x, 0.0, -field_m.y}));
        start.state = simulation::parked_state(aircraft, position,
                                               field.heading_rad() + layout.stand_heading_rad, ground);
        return start;
    }
    simulation::AircraftState& state = start.state;
    state.position_ecef_m = field.position_to_ecef(
        kAirLocalM + kAirStepM * glm::dvec3(row.side * row.number, row.number, row.number));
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

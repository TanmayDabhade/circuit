#pragma once

#include "simulation/flight_parameters.h"

#include "simulation/ground_reaction.h"

#include <optional>
#include <string>
#include <variant>

namespace circuit::simulation {

/// Fixed properties of an aircraft type, loaded from its data file and never changed while flying.
///
/// Version 1 holds what the current step uses. The flight-dynamics work extends it with wing, drag, engine,
/// flap and gear-strut data; the values to migrate are listed in docs/engineering/CODEX_HANDOFF.md.
struct AircraftConfiguration {
    std::string id;   ///< Stable identifier for files, saves and the network, e.g. "f16c". Never reused.
    std::string name; ///< For people.

    double empty_mass_kg = 0.0;
    double payload_mass_kg = 0.0;
    double fuel_capacity_kg = 0.0;

    /// Height of the aircraft origin above the ground when standing on its wheels.
    double origin_height_m = 0.0;

    bool retractable_gear = false;
    double gear_travel_time_s = 0.0; ///< Full extension or retraction. Unused with fixed gear.
    /// Time for a control surface to go from neutral to full deflection.
    double surface_travel_time_s = 0.0;

    AeroParameters aero;
    FlapParameters flaps;
    GearParameters gear;
    std::optional<SpeedBrakeParameters> speed_brake;
    std::optional<HookParameters> hook;
    std::optional<VectoringParameters> vectoring; ///< Of the thrust of a jet.
    bool launch_bar = false;                      ///< On the nose gear: a catapult can take it along.
    std::optional<GroundRig> ground_rig;          ///< Absent for analytical test bodies.
    ResponseParameters response;
    std::variant<JetParameters, PistonParameters> engine;
};

} // namespace circuit::simulation

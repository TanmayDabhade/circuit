#pragma once

#include "engine/core/result.h"
#include "simulation/aircraft_simulation.h"
#include "simulation/geodesy.h"

#include <optional>
#include <string_view>

namespace circuit::game {

enum class StartPlace {
    kRunway, ///< Standing on the centreline at the south end, facing north.
    kStand,  ///< Parked at the middle of the apron, facing the taxiway.
    kAir,    ///< Level flight 600 m up, 6 km south of the runway's middle, towards it.
};

/// "runway", "stand" or "air".
std::optional<StartPlace> start_from_name(std::string_view name);
std::string_view name_of(StartPlace start);

struct FlightStart {
    simulation::AircraftState state;
    simulation::AircraftControls levers; ///< Throttle, flaps and gear that go with the state.
};

/// `airfield` is the frame of the runway's middle, with -Z along the runway to the north. Fails if the
/// aircraft cannot fly level at the start's speed.
core::Result<FlightStart> flight_start(StartPlace place, const simulation::AircraftConfiguration& aircraft,
                                       const simulation::LocalFrame& airfield,
                                       const simulation::SurfaceQuery& ground);

} // namespace circuit::game

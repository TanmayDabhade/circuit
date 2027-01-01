#pragma once

#include "engine/core/result.h"
#include "simulation/aircraft_simulation.h"
#include "world/field_frame.h"
#include "world/terrain_function.h"

#include <optional>
#include <string_view>

namespace circuit::game {

enum class StartPlace {
    kRunway, ///< Standing on the centreline at the near end, facing along the runway.
    kStand,  ///< Parked at the middle of the apron, facing the taxiway.
    kAir,    ///< Level flight 600 m above the field, 6 km before the runway's middle, towards it.
};

/// "runway", "stand" or "air".
std::optional<StartPlace> start_from_name(std::string_view name);
std::string_view name_of(StartPlace start);

struct FlightStart {
    simulation::AircraftState state;
    simulation::AircraftControls levers; ///< Throttle, flaps and gear that go with the state.
    double parallel_m = 0.0;             ///< Centreline offset for scoring a parallel runway landing.
};

/// The frame of the airport's runway in the world.
world::FieldFrame field_frame(const world::Airfield& airport);

/// `field` is the frame of the airport's runway. Fails if the aircraft cannot fly level at the start's speed.
core::Result<FlightStart> flight_start(StartPlace place, const simulation::AircraftConfiguration& aircraft,
                                       const world::Airfield& airport, const world::FieldFrame& field,
                                       const simulation::SurfaceQuery& ground);

} // namespace circuit::game

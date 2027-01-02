#pragma once

#include "engine/core/result.h"
#include "simulation/aircraft_simulation.h"
#include "world/carrier.h"
#include "world/field_frame.h"
#include "world/terrain_function.h"

#include <cstddef>
#include <optional>
#include <string_view>

namespace circuit::game {

enum class StartPlace {
    kRunway,  ///< Standing on the centreline at the near end, facing along the runway.
    kStand,   ///< Parked at the middle of the apron, facing the taxiway.
    kCold,    ///< The same with the engine off and the parking brake set.
    kAir,     ///< Level flight 600 m above the field, 6 km before the runway's middle, towards it.
    kCarrier, ///< On the first catapult of the ship. Only for aircraft with a launch bar.
};

/// "runway", "stand", "cold", "air" or "carrier".
std::optional<StartPlace> start_from_name(std::string_view name);
std::string_view name_of(StartPlace start);

struct FlightStart {
    simulation::AircraftState state;
    simulation::AircraftControls levers; ///< Throttle, flaps and gear that go with the state.
    double parallel_m = 0.0;             ///< Centreline offset for scoring a parallel runway landing.
};

/// The frame of the airport's runway in the world.
world::FieldFrame field_frame(const world::Airfield& airport);

/// `field` is the frame of the airport's runway, `carrier` the place of the ship if there is one; then
/// `ground` has its deck. Fails if the aircraft cannot fly level at the start's speed, or cannot start from
/// the ship.
///
/// `slot` keeps players apart, 0 for one alone: in pairs along the runway, each on another stand, staggered
/// in the air, and on one of the four catapults. If all stands are taken it is a place on the runway.
core::Result<FlightStart> flight_start(StartPlace place, const simulation::AircraftConfiguration& aircraft,
                                       const world::Airfield& airport, const world::FieldFrame& field,
                                       const simulation::SurfaceQuery& ground,
                                       const world::CarrierPose* carrier = nullptr, std::size_t slot = 0);

} // namespace circuit::game

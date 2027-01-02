#pragma once

#include "aircraft/stores.h"
#include "engine/core/result.h"
#include "game/cloud_cover.h"
#include "game/command_line.h"
#include "game/flight_start.h"
#include "game/local_time.h"
#include "game/weather.h"
#include "world/terrain_function.h"

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace circuit::game {

/// Everything that has to be decided before a flight is loaded.
struct FlightPlan {
    world::Airfield airport;
    std::string aircraft_id = "f16c";
    aircraft::Loadout loadout = aircraft::loadout_presets().front().loadout;
    StartPlace start = StartPlace::kRunway;
    std::chrono::minutes local_time = kDefaultLocalTime; ///< Since midnight.
    CloudCover clouds = CloudCover::kClear;
    WindStrength wind = WindStrength::kCalm;
    std::size_t slot = 0;     ///< The starting place, as in flight_start(); other players have others.
    double ship_time_s = 0.0; ///< How long the ship has been under way. The same for all players.
};

/// The flight that the options ask for. Fails if there is no such airport.
core::Result<FlightPlan> flight_plan(const CommandLine& options, std::span<const world::Airfield> airports);

struct AircraftChoice {
    std::string id;
    std::string name;
    simulation::AircraftConfiguration configuration; ///< Without stores.
    bool has_model = false;                          ///< Without a 3D model it cannot be flown in the game.
};

/// All aircraft in `folder`, which is assets/aircraft, the flyable ones first.
core::Result<std::vector<AircraftChoice>> load_aircraft_choices(const std::filesystem::path& folder);

} // namespace circuit::game

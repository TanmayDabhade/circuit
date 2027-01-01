#pragma once

#include "aircraft/stores.h"
#include "engine/core/result.h"
#include "engine/net/address.h"
#include "engine/net/protocol.h"
#include "engine/rendering/graphics_quality.h"
#include "game/flight_start.h"
#include "game/local_time.h"
#include "simulation/aircraft_controls.h"

#include <chrono>
#include <filesystem>
#include <glm/vec2.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace circuit::game {

struct CommandLine {
    bool show_help = false;
    bool show_version = false;
    bool check_resources = false;                    ///< Verify the data files and exit.
    bool headless = false;                           ///< Render without a window, on a fixed clock.
    std::optional<int> frames;                       ///< Exit after this many frames.
    std::optional<std::filesystem::path> screenshot; ///< Save the last frame as PNG.
    std::optional<glm::uvec2> size;
    std::optional<rendering::GraphicsQuality> quality;
    bool skip_menu = false;       ///< The options already say which flight.
    std::string airport = "BHAL"; ///< As in assets/world/airfields.txt.
    StartPlace start = StartPlace::kRunway;
    std::chrono::minutes local_time = kDefaultLocalTime;                     ///< Since midnight.
    std::string aircraft = "f16c";                                           ///< A folder in assets/aircraft.
    aircraft::Loadout loadout = aircraft::loadout_presets().front().loadout; ///< For that aircraft.
    std::string view = "chase";
    bool host = false;                          ///< Open a game for others at once.
    std::optional<net::Address> public_address; ///< Where friends reach a game hosted here.
    std::optional<std::string> join;            ///< An invitation to another game.
    net::Team team = net::Team::kBlue;
    std::optional<std::filesystem::path> record;               ///< Save the commands of the flight here.
    std::optional<std::filesystem::path> replay;               ///< Fly the commands saved here.
    std::optional<simulation::AircraftControls> held_controls; ///< Replaces keyboard flight controls.
};

core::Result<CommandLine> parse_command_line(std::span<const std::string_view> arguments);

std::string_view command_line_help();

/// "low", "balanced" or "high".
std::optional<rendering::GraphicsQuality> quality_from_name(std::string_view name);

} // namespace circuit::game

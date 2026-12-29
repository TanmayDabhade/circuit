#pragma once

#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "game/command_line.h"
#include "game/settings.h"

#include <filesystem>

namespace circuit::game {

/// Runs the simulator until the player quits or the requested number of frames is done.
/// `user_directory` receives screenshots taken with F12.
core::Result<void> run_application(const CommandLine& options, const Settings& settings,
                                   const core::ResourceStore& resources,
                                   const std::filesystem::path& user_directory);

} // namespace circuit::game

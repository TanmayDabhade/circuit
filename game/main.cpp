#include "engine/core/file.h"
#include "engine/core/log.h"
#include "engine/core/resource_store.h"
#include "engine/platform/platform.h"
#include "game/application.h"
#include "game/command_line.h"
#include "game/settings.h"

#include <SDL3/SDL_main.h> // Supplies the Windows entry point and UTF-8 arguments.
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace circuit;

/// Reports a fatal problem in the log and, when someone is likely to be watching, in a dialog.
int fail(const std::string& message, bool interactive) {
    core::log_error("{}", message);
    if (interactive) {
        platform::show_error_dialog(message);
    }
    return EXIT_FAILURE;
}

int run(std::span<const std::string_view> arguments) {
    const auto parsed = game::parse_command_line(arguments);
    if (!parsed) {
        std::cerr << parsed.error().message << "\n\n" << game::command_line_help();
        return 2;
    }
    const game::CommandLine& options = parsed.value();
    if (options.show_help) {
        std::cout << game::command_line_help();
        return EXIT_SUCCESS;
    }
    if (options.show_version) {
        std::cout << "Circuit " CIRCUIT_VERSION "\n";
        return EXIT_SUCCESS;
    }
    // A run that ends by itself is a script or a test, which a dialog would hang.
    const bool interactive = !options.headless && !options.check_resources && !options.frames;

    std::filesystem::path user_directory;
    game::Settings settings;
    std::optional<std::filesystem::path> settings_file;
    if (interactive) { // Automated runs neither read nor write the player's files.
        auto directory = platform::user_directory();
        if (!directory) {
            return fail(directory.error().message, interactive);
        }
        user_directory = std::move(directory).value();
        if (!core::open_log_file(user_directory / "circuit.log")) {
            core::log_warning("Could not open a log file in {}", core::to_utf8(user_directory));
        }
        const std::filesystem::path file = user_directory / "settings.cfg";
        if (const auto loaded = game::load_settings(file)) {
            settings = loaded.value();
            settings_file = file; // A damaged one is left for the player to mend.
        } else {
            core::log_warning("Using default settings: {}", loaded.error().message);
        }
    }
    core::log_info("Circuit " CIRCUIT_VERSION);

    const auto resource_directory = platform::resource_directory();
    if (!resource_directory) {
        return fail(resource_directory.error().message, interactive);
    }
    const auto resources = core::ResourceStore::open(resource_directory.value());
    if (!resources) {
        return fail(resources.error().message + "\n\nPlease reinstall Circuit.", interactive);
    }
    core::log_info("Verified {} data files", resources.value().file_count());
    if (options.check_resources) {
        return EXIT_SUCCESS;
    }
    if (const auto finished =
            game::run_application(options, settings, resources.value(), user_directory, settings_file);
        !finished) {
        return fail(finished.error().message, interactive);
    }
    return EXIT_SUCCESS;
}

} // namespace

// Only reporting an error could still throw. NOLINTNEXTLINE(bugprone-exception-escape)
int main(int argc, char* argv[]) {
    try {
        const std::vector<std::string_view> arguments(argv + 1, argv + argc);
        return run(arguments);
    } catch (const std::exception& error) {
        return fail(std::string("Unexpected error: ") + error.what(), false);
    }
}

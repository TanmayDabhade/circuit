#include "engine/core/log.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>
#include <system_error>

namespace circuit::core {
namespace {

struct LogState {
    std::mutex mutex;
    std::ofstream file;
    LogLevel minimum = LogLevel::kInfo;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
};

LogState& log_state() {
    static LogState state;
    return state;
}

std::string_view level_name(LogLevel level) {
    switch (level) {
    case LogLevel::kDebug:
        return "debug";
    case LogLevel::kInfo:
        return "info";
    case LogLevel::kWarning:
        return "warning";
    case LogLevel::kError:
        return "error";
    }
    return "unknown";
}

} // namespace

void log_message(LogLevel level, std::string_view message) {
    LogState& state = log_state();
    const std::scoped_lock lock(state.mutex);
    if (level < state.minimum) {
        return;
    }
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - state.start;
    const std::string line = std::format("[{:9.3f}] {:7} {}\n", elapsed.count(), level_name(level), message);
    std::cerr << line;
    if (state.file.is_open()) {
        // Flush every line: the last lines before a crash are the ones that matter.
        state.file << line << std::flush;
    }
}

bool open_log_file(const std::filesystem::path& path) {
    LogState& state = log_state();
    const std::scoped_lock lock(state.mutex);
    std::error_code ignored; // A missing previous log is the normal first run.
    std::filesystem::path previous = path;
    previous += ".previous";
    std::filesystem::rename(path, previous, ignored);
    state.file.open(path, std::ios::trunc);
    return state.file.is_open();
}

void set_log_level(LogLevel minimum) {
    LogState& state = log_state();
    const std::scoped_lock lock(state.mutex);
    state.minimum = minimum;
}

} // namespace circuit::core

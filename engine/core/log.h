#pragma once

#include <filesystem>
#include <format>
#include <string_view>
#include <utility>

namespace circuit::core {

enum class LogLevel { kDebug, kInfo, kWarning, kError };

/// Writes one line to stderr and, once open_log_file() succeeded, to the log file. Safe from any thread.
/// The log is the one piece of process-wide mutable state in the engine: failures anywhere must be
/// reportable.
void log_message(LogLevel level, std::string_view message);

/// Starts a fresh log file, keeping the previous one as "<name>.previous". Returns false if it cannot be
/// opened.
bool open_log_file(const std::filesystem::path& path);

void set_log_level(LogLevel minimum);

template <typename... Args> void log_debug(std::format_string<Args...> format, Args&&... args) {
    log_message(LogLevel::kDebug, std::format(format, std::forward<Args>(args)...));
}
template <typename... Args> void log_info(std::format_string<Args...> format, Args&&... args) {
    log_message(LogLevel::kInfo, std::format(format, std::forward<Args>(args)...));
}
template <typename... Args> void log_warning(std::format_string<Args...> format, Args&&... args) {
    log_message(LogLevel::kWarning, std::format(format, std::forward<Args>(args)...));
}
template <typename... Args> void log_error(std::format_string<Args...> format, Args&&... args) {
    log_message(LogLevel::kError, std::format(format, std::forward<Args>(args)...));
}

} // namespace circuit::core

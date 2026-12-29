#pragma once

#include "engine/core/result.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::core {

/// Reads a whole file. The error names the path.
Result<std::vector<std::uint8_t>> read_file(const std::filesystem::path& path);

/// Paths as UTF-8 text, for messages, the command line and SDL. std::filesystem::path's own conversions use
/// the system code page on Windows, which garbles some names and throws for others.
std::string to_utf8(const std::filesystem::path& path);
std::filesystem::path path_from_utf8(std::string_view text);

} // namespace circuit::core

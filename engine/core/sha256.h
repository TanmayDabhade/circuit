#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace circuit::core {

/// SHA-256 (FIPS 180-4) as lowercase hexadecimal. Detects damaged files; it is not used for security.
std::string sha256_hex(std::span<const std::uint8_t> bytes);

} // namespace circuit::core

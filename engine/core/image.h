#pragma once

#include <cstdint>
#include <vector>

namespace circuit::core {

/// 8-bit sRGB pixels with alpha, rows from top to bottom, no padding.
struct Image {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba;
};

} // namespace circuit::core

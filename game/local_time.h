#pragma once

#include <chrono>

namespace circuit::game {

/// Afternoon, with the sun 38 degrees high.
inline constexpr std::chrono::minutes kDefaultLocalTime = std::chrono::hours(15) + std::chrono::minutes(10);

} // namespace circuit::game

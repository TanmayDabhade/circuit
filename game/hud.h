#pragma once

#include "engine/core/image.h"
#include "game/frame_statistics.h"
#include "game/panel.h"

#include <glm/vec2.hpp>
#include <string_view>

namespace circuit::game {

/// Height of capitals in the text over the picture: 1/50 of the window's height, so it covers the same part
/// of every window and display, but never too small to read.
float hud_capital_px(glm::uvec2 window_px);

/// Speed, height and heading.
core::Image readout_image(const Instruments& now, glm::uvec2 window_px);

core::Image statistics_image(const FrameStatistics::Summary& now, glm::uvec2 window_px);

/// A message, not empty, on lines of at most half the window's width. Urgent ones are amber.
core::Image message_image(std::string_view message, bool urgent, glm::uvec2 window_px);

} // namespace circuit::game

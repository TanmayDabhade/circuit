#pragma once

#include "engine/net/protocol.h"
#include "game/ui_panel.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <optional>
#include <string>
#include <vector>

namespace circuit::game {

/// The radio as the player sees it.
struct RadioView {
    std::uint8_t channel = net::kSquadChannel; ///< As in net::Profile.
    bool talking = false;
    float level = 0.0F;                  ///< Of the own voice, 0 to 1.
    std::vector<std::uint16_t> speakers; ///< Whom one hears.
    glm::vec2 left_top_px{0.0F};
    std::string keys = "C: talk  L: channel"; ///< As the player chose them.
};

/// "SQUAD", "PRIVATE 2", "OFF"
std::string channel_name(std::uint8_t channel);
/// The next one, and after the last the first.
std::uint8_t next_channel(std::uint8_t channel);

/// A line for each channel with the pilots who are on it. Those who speak are green.
UiPanel radio_panel(const RadioView& radio, const net::Roster& roster, std::uint16_t own_id,
                    glm::uvec2 window_px);
/// The channel whose line is at a point of the window.
std::optional<std::uint8_t> channel_at(const RadioView& radio, glm::vec2 pointer_px, glm::uvec2 window_px);

} // namespace circuit::game

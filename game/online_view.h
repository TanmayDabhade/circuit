#pragma once

#include "engine/net/protocol.h"
#include "engine/rendering/renderer.h"
#include "game/multiplayer.h"
#include "game/radio_panel.h"
#include "game/ui_panel.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <optional>
#include <string>
#include <vector>

namespace circuit::game {

/// What the launch screen shows of a game with others.
struct OnlineView {
    bool active = false;
    bool joined = false;
    bool leads = true; ///< Time of day and clouds are this player's.
    bool trouble = false;
    std::string status;
    std::string code;
    std::string reach; ///< Who can join with the code, for the host.
    std::uint16_t own_id = 0;
    net::Roster roster;
    std::vector<Multiplayer::News> news;
    std::vector<std::string> nearby; ///< Names of games in this network.
};
OnlineView online_view(Multiplayer& multiplayer);

/// On a dark background.
TextColor team_color(net::Team team);

/// Where a point of the render frame is in the window. Nothing behind the camera or outside the picture.
std::optional<glm::vec2> in_window(const glm::dvec3& render_position_m, const rendering::CameraView& camera,
                                   glm::uvec2 window_px);

/// A name over another aircraft.
struct NameTag {
    glm::vec2 at_px{0.0F};
    std::string text;
    net::Team team = net::Team::kBlue;
};
/// "GOOSE  F-16C  3.2 NM"
std::string tag_text(const OtherPilot& pilot, std::string_view aircraft, double distance_m);

/// What lies over the picture in flight.
struct OnlineOverlay {
    std::vector<NameTag> tags;
    std::vector<Multiplayer::News> news; ///< Those still fresh.
    std::optional<std::string> typed;    ///< The line being written.
    bool to_team = false;
    bool show_roster = false;
    net::Roster roster;
    std::uint16_t own_id = 0;
    std::optional<RadioView> radio; ///< The panel at the left edge.
};
/// Always as many panels, some of them empty: a tag for every other player, the messages, the roster and the
/// radio.
inline constexpr std::size_t kOnlinePanels = net::kMaxPlayers + 2;
std::vector<UiPanel> online_panels(const OnlineOverlay& overlay, glm::uvec2 window_px);

/// Both teams with their pilots, in two columns from `top`. Returns where they end.
float describe_teams(UiPanel& panel, const net::Roster& roster, std::uint16_t own_id, float top,
                     float capital);

} // namespace circuit::game

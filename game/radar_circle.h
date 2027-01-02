#pragma once

#include "engine/core/image.h"
#include "game/map_tablet.h"
#include "game/route.h"
#include "world/terrain_function.h"

#include <glm/vec2.hpp>
#include <span>
#include <string>
#include <vector>

namespace circuit::game {

/// The round map in the corner of the window, the own aircraft in its middle and its nose up: a compass
/// rose, other players, airfields, the ship and the route. It finds the way and nothing else.
struct RadarCircle {
    Ownship own;
    std::span<const MapContact> contacts;
    std::span<const world::Airfield> airfields;
    const RouteFollower* route = nullptr;
    double range_nm = 20.0;    ///< At the rose.
    std::string map_key = "M"; ///< As the player chose them, for the hint without a route.
    std::string range_key = "N";
};

/// Nautical miles that can be chosen, and the one that the next key press brings; 0 for no map.
double next_radar_range(double range_nm);

/// Where the picture ends, from its top and from its left edge.
glm::vec2 radar_size_px(glm::uvec2 window_px);
/// What stays the same under every picture of a window of this size. It takes longer than the rest.
core::Image radar_glass(glm::uvec2 window_px);
/// Drawn on that glass: with speed, altitude and the next point of the route below it, so it replaces the
/// readout.
core::Image radar_image(const RadarCircle& radar, const core::Image& glass, glm::uvec2 window_px);
/// Where a place of the map is in that picture. Places out of range are outside the rose.
glm::vec2 radar_px(const RadarCircle& radar, const world::MapPositionKm& position_km, glm::uvec2 window_px);

} // namespace circuit::game

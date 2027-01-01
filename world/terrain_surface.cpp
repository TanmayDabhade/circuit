#include "world/terrain_surface.h"

#include "world/terrain_tiles.h"

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <numbers>

namespace circuit::world {

TerrainSurface::TerrainSurface(const TerrainFunction& terrain) : terrain_(&terrain) {
    for (const Airfield& airfield : terrain.airfields()) {
        airports_.push_back(airport_layout(airfield));
        for (const double along : arresting_cables(airfield)) {
            const double half_width = airfield.runway_width_m() / 2.0;
            const auto end = [&](double right) {
                return simulation::ecef_from_geodetic(
                    geodetic_from_map(map_from_field(airfield, {right, along}), airfield.elevation_m));
            };
            cables_.push_back({map_from_field(airfield, {0.0, along}),
                               {.from_ecef_m = end(-half_width), .to_ecef_m = end(half_width)}});
        }
    }
}

simulation::SurfaceSample TerrainSurface::sample(const simulation::GeodeticPosition& position) const {
    constexpr double kPi = std::numbers::pi;
    constexpr double kAirportRadiusKm = 2.0; // No pavement is farther from the middle of its runway.
    constexpr double kRows = static_cast<double>(kTileCells << kFinestTileLevel);
    constexpr double kStep = kPi / kRows;

    // The cell of the finest grid, and the place in it, from the north-west.
    const double east = (position.longitude_rad + kPi -
                         2.0 * kPi * std::floor((position.longitude_rad + kPi) / (2.0 * kPi))) /
                        kStep;
    const double south = (kPi / 2.0 - position.latitude_rad) / kStep;
    const double column = std::clamp(std::floor(east), 0.0, 2.0 * kRows - 1.0);
    const double row = std::clamp(std::floor(south), 0.0, kRows - 1.0);
    const auto i = static_cast<int>(column);
    const auto j = static_cast<int>(row);
    const TileKey key{kFinestTileLevel, i / kTileCells, j / kTileCells};
    const auto vertex = [&](int right, int down) {
        return tile_vertex(*terrain_, key, i % kTileCells + right, j % kTileCells + down);
    };

    // The same diagonal as build_tile() draws, from south-west to north-east.
    const glm::dvec3 north_east = vertex(1, 0);
    const glm::dvec3 south_west = vertex(0, 1);
    const bool north_west_half = east - column + south - row <= 1.0;
    const glm::dvec3 third = north_west_half ? vertex(0, 0) : vertex(1, 1);
    const glm::dvec3 across = north_west_half ? glm::cross(south_west - third, north_east - third)
                                              : glm::cross(north_east - third, south_west - third);

    simulation::GeodeticPosition foot = position;
    foot.height_m = 0.0;
    const glm::dvec3 up = simulation::LocalFrame(foot).vector_to_ecef({0.0, 1.0, 0.0});
    const double area = glm::length(across);

    simulation::SurfaceSample result;
    result.normal_ecef = area > 1e-6 ? across / area : up; // At a pole the cell has no width.
    // Where the vertical through the position meets the plane of the triangle.
    result.height_m = glm::dot(third - simulation::ecef_from_geodetic(foot), result.normal_ecef) /
                      glm::dot(up, result.normal_ecef);

    const MapPositionKm place = map_from_geodetic(position);
    for (std::size_t k = 0; k < airports_.size(); ++k) {
        const Airfield& airfield = terrain_->airfields()[k];
        const glm::dvec2 offset_km = glm::abs(place - airfield.centre_km);
        if (std::max(offset_km.x, offset_km.y) < kAirportRadiusKm) {
            result.kind = airports_[k].surface_at(field_from_map(airfield, place));
        }
    }
    if (result.kind == simulation::SurfaceKind::kTerrain && terrain_->at(place).water) {
        result.kind = simulation::SurfaceKind::kWater;
    }
    return result;
}

std::optional<simulation::ArrestingCable>
TerrainSurface::arresting_cable(const simulation::GeodeticPosition& position) const {
    constexpr double kReachKm = 0.1;
    const MapPositionKm place = map_from_geodetic(position);
    for (const Cable& cable : cables_) {
        if (glm::distance(cable.middle_km, place) < kReachKm) {
            return cable.ends;
        }
    }
    return std::nullopt;
}

} // namespace circuit::world

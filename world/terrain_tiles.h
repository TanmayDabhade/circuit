#pragma once

#include "engine/core/mesh_data.h"
#include "simulation/geodesy.h"
#include "world/terrain_function.h"

#include <array>
#include <compare>
#include <cstdint>
#include <glm/vec3.hpp>
#include <set>
#include <span>
#include <vector>

namespace circuit::world {

/// A square of latitude and longitude. Level z has 2^(z+1) columns from 180 W and 2^z rows from the north
/// pole.
struct TileKey {
    int level = 0;
    int column = 0;
    int row = 0;

    auto operator<=>(const TileKey&) const = default;

    std::array<TileKey, 4> children() const;
    double size_rad() const;
};

inline constexpr int kFinestTileLevel = 14; ///< 1.2 km wide, a vertex every 19 m.
inline constexpr int kFinestSeaLevel = 9;   ///< Open sea has nothing more to show.
inline constexpr int kTileCells = 64;       ///< Along each side.

/// Corner `column`, `row` of the tile's cells, 0 to kTileCells from the north-west, in ECEF. Tiles that share
/// a corner, of any level, get the same bits.
glm::dvec3 tile_vertex(const TerrainFunction& terrain, const TileKey& key, int column, int row);

struct TerrainTile {
    glm::dvec3 centre_ecef_m{0.0};
    /// Positions are ECEF axes relative to the centre. The grid comes first, row by row from the north-west;
    /// then a skirt that hangs from the edges and hides cracks to neighbours of other levels. UVs are metres
    /// east and south, less a multiple of 4,096 that keeps them small, so textures that repeat within that
    /// continue across tiles. Colours say what covers the ground, each from none to all: forest (red), sand
    /// (green), snow (blue), water (alpha).
    core::MeshData mesh;
    core::MeshData scenery; ///< What stands on it, from build_scenery(). Empty for coarse tiles.
};

/// Safe to call from several threads at once.
TerrainTile build_tile(const TerrainFunction& terrain, const TileKey& key);

/// Distance to the nearest place in the tile that ground could reach. `camera_ecef_m` is the same place as
/// `camera`.
double tile_distance_m(const TileKey& key, const simulation::GeodeticPosition& camera,
                       const glm::dvec3& camera_ecef_m);

/// Chooses the tiles to show: finer ones near the camera. Together they cover the Earth once.
class TileSelection {
public:
    /// `terrain` must outlive the selection.
    explicit TileSelection(const TerrainFunction& terrain) : terrain_(&terrain) {}

    /// Depends on the camera's place and never its direction. A tile splits closer than it merges, so an
    /// aircraft that circles does not make tiles come and go.
    void update(const simulation::GeodeticPosition& camera);

    std::span<const TileKey> tiles() const { return tiles_; }
    /// The tiles above them.
    const std::set<TileKey>& split() const { return split_; }

private:
    void visit(const TileKey& key, const simulation::GeodeticPosition& camera,
               const glm::dvec3& camera_ecef_m, std::set<TileKey>& split);

    const TerrainFunction* terrain_;
    std::set<TileKey> split_; ///< Tiles shown as their children since the last update.
    std::vector<TileKey> tiles_;
};

} // namespace circuit::world

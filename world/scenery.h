#pragma once

#include "engine/core/mesh_data.h"
#include "world/terrain_function.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace circuit::world {

// What stands on the ground: trees, hedgerows, farms and villages. shaders/terrain.mat draws forests, fields
// and roads from noise; the functions here compute the same noise, so that each thing stands where the
// picture of the ground has it. Nobody can touch any of it: TerrainSurface does not know it.
//
// Places are metres east of 180 W and south of the north pole, as texture coordinates of the terrain are
// before multiples of 4,096 are taken off.

/// Tiles coarser than this have no scenery. Finer ones show more and smaller things.
inline constexpr int kCoarsestSceneryLevel = 12;

/// The pattern of the ground at a place, as in shaders/terrain.mat.
struct GroundPattern {
    double wander = 0.0; ///< Moves the edge of forests, -0.5 to 0.5.
    double farmed = 0.0; ///< 0 to 1.
    double road_m = 0.0; ///< To the middle of the nearest road.
};
GroundPattern ground_pattern(const glm::dvec2& place_m);

/// The middles of the hedges within a rectangle, as straight pieces of about 32 m.
struct HedgePiece {
    glm::dvec2 from_m{0.0};
    glm::dvec2 to_m{0.0};
};
std::vector<HedgePiece> hedges(const glm::dvec2& north_west_m, const glm::dvec2& south_east_m);

/// The ground of a terrain tile, for putting things on it.
struct SceneryGround {
    const core::MeshData* mesh = nullptr; ///< As build_tile() makes it, the grid first.
    int cells = 0;                        ///< Along each side.
    int level = 0;
    glm::dvec2 north_west_m{0.0};
    glm::dvec2 cell_m{1.0};
    glm::vec3 east{0.0F}; ///< Unit vectors in the axes of the mesh, good for the whole tile.
    glm::vec3 up{0.0F};
};

/// Everything that stands on a tile, as a mesh in the axes of the tile for shaders/scenery.mat. Neighbouring
/// tiles of a level never show a thing twice. Without UVs. Empty where nothing grows.
core::MeshData build_scenery(const TerrainFunction& terrain, const SceneryGround& ground);

} // namespace circuit::world

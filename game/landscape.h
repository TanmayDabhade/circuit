#pragma once

#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "simulation/geodesy.h"
#include "world/terrain_function.h"
#include "world/terrain_streamer.h"

#include <map>
#include <optional>
#include <vector>

namespace circuit::game {

/// The picture of the generated world: terrain tiles that come and go around the aircraft, and the pavement
/// of the airports.
class Landscape {
public:
    /// `renderer` and `terrain` must outlive the landscape.
    static core::Result<Landscape> load(rendering::Renderer& renderer, const core::ResourceStore& resources,
                                        const world::TerrainFunction& terrain);

    enum class Wait {
        kNo,          ///< Coarser ground stands in for what is not ready.
        kForAllTiles, ///< For the first picture, and for pictures that must not depend on timing.
    };
    /// Once per frame. `centre_ecef_m` is where detail is needed; cameras stay near the aircraft.
    core::Result<void> update(const glm::dvec3& centre_ecef_m, Wait wait);

    /// Call when the render frame has moved, and once at the start.
    void place(const simulation::LocalFrame& render_frame);

private:
    struct Piece {
        glm::dvec3 centre_ecef_m{0.0};
        rendering::GroundMeshId mesh;
        std::optional<rendering::GroundMeshId> scenery; ///< What stands on a tile.
    };

    Landscape(rendering::Renderer& renderer, const world::TerrainFunction& terrain,
              rendering::MaterialId terrain_material, rendering::MaterialId scenery_material);

    core::Result<Piece> add(const core::MeshData& mesh, const glm::dvec3& centre_ecef_m,
                            rendering::MaterialId material);

    rendering::Renderer* renderer_;
    rendering::MaterialId terrain_material_;
    rendering::MaterialId scenery_material_;
    simulation::LocalFrame render_frame_;
    world::TerrainStreamer streamer_;
    std::map<world::TileKey, Piece> tiles_;
    std::vector<Piece> airports_;
};

} // namespace circuit::game

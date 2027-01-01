#pragma once

#include "simulation/surface_query.h"
#include "world/airport_layout.h"
#include "world/terrain_function.h"

#include <optional>
#include <vector>

namespace circuit::world {

/// The ground wheels touch: the triangles of the finest tiles, not the smooth function behind them, so that
/// nothing floats or sinks in the picture. Works anywhere at once, whether or not the tile is loaded or
/// drawn.
///
/// Open sea is drawn with coarser tiles, which sag by up to 15 mm between their vertices.
class TerrainSurface final : public simulation::SurfaceQuery {
public:
    /// `terrain` must outlive the surface.
    explicit TerrainSurface(const TerrainFunction& terrain);

    simulation::SurfaceSample sample(const simulation::GeodeticPosition& position) const override;
    std::optional<simulation::ArrestingCable>
    arresting_cable(const simulation::GeodeticPosition& position) const override;

private:
    const TerrainFunction* terrain_;
    std::vector<AirportLayout> airports_; ///< In the order of terrain_->airfields().
    struct Cable {
        MapPositionKm middle_km{0.0};
        simulation::ArrestingCable ends;
    };
    std::vector<Cable> cables_;
};

} // namespace circuit::world

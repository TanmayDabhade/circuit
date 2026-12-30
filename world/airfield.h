#pragma once

#include "engine/core/mesh_data.h"
#include "simulation/geodesy.h"
#include "simulation/surface_query.h"
#include "world/airport_layout.h"

namespace circuit::world {

/// One runway, described in SI units. Defaults are a plausible 3,000 m precision-approach runway.
struct RunwayDefinition {
    double length_m = 3000.0;
    double width_m = 45.0;
    double shoulder_width_m = 7.5;
};

/// Meshes in the airfield's local frame: origin at the runway centre, +X east, +Y up, -Z north. The runway
/// runs north-south, so the ends are 36 (south end, flown northward) and 18. UVs of the ground and pavement
/// are the local x and z in metres; the materials build their patterns from them.
struct AirfieldMeshes {
    core::MeshData ground;
    core::MeshData pavement;
    core::MeshData markings;
};

/// Layers are separated vertically so none share a depth. The runway surface is at y = 0, where wheels stand.
inline constexpr float kGroundLayerM = -0.05F;
inline constexpr float kMarkingLayerM = 0.01F;

/// `ground_extent_m` is the distance from the centre to each edge of the square of ground.
AirfieldMeshes build_airfield(const RunwayDefinition& runway, double ground_extent_m);

/// Flat ground tangent to the ellipsoid at the airfield, matching what build_airfield draws: the ellipsoid
/// drops 0.18 m below it at the ends of a 3 km runway. Valid within a few tens of kilometres.
class FlatAirfieldSurface final : public simulation::SurfaceQuery {
public:
    /// `layout` adds taxiways, for a runway to the north.
    FlatAirfieldSurface(const simulation::GeodeticPosition& centre, const RunwayDefinition& runway,
                        AirportLayout layout = {});

    simulation::SurfaceSample sample(const simulation::GeodeticPosition& position) const override;

    const simulation::LocalFrame& frame() const { return frame_; }

private:
    simulation::LocalFrame frame_;
    RunwayDefinition runway_;
    AirportLayout layout_;
};

} // namespace circuit::world

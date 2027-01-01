#pragma once

#include "engine/core/mesh_data.h"
#include "simulation/surface_query.h"
#include "world/terrain_function.h"

#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace circuit::world {

/// A place on an airfield in metres from the middle of the runway: x to the right of the runway's heading, y
/// along it.
using FieldPositionM = glm::dvec2;

MapPositionKm map_from_field(const Airfield& airfield, const FieldPositionM& position);
FieldPositionM field_from_map(const Airfield& airfield, const MapPositionKm& position);

/// A rectangle along the runway's axes. Rectangles of one airport touch but do not overlap.
struct Pavement {
    enum class Kind { kRunway, kTaxiway, kApron };
    Kind kind = Kind::kTaxiway;
    FieldPositionM from_m{0.0};
    FieldPositionM to_m{0.0}; ///< Both coordinates larger than from_m.

    bool contains(const FieldPositionM& position) const;
};

/// A place on the painted line that taxiing aircraft follow.
struct TaxiNode {
    enum class Kind {
        kRunway,  ///< On the runway's centreline.
        kHold,    ///< The only way onto the runway; wait here for the tower.
        kTaxiway, ///< A junction on the parallel taxiway.
        kStand,   ///< Parked, with the nose towards the taxiway.
    };
    Kind kind = Kind::kTaxiway;
    FieldPositionM position_m{0.0};
};

/// A straight piece of the line between two nodes, usable both ways.
struct TaxiEdge {
    int from = 0; ///< Index into AirportLayout::nodes.
    int to = 0;
};

/// Everything that follows from one line of airfields.txt, by the rules in
/// docs/reference/WORLD_GENERATION.md.
struct AirportLayout {
    std::vector<Pavement> pavements; ///< The runway first.
    std::vector<TaxiNode> nodes;
    std::vector<TaxiEdge> edges;
    std::vector<int> stands; ///< Indices of the stand nodes, along the runway's heading.
    /// Where a stand's nose points, from the runway's heading, clockwise.
    double stand_heading_rad = 0.0;

    /// kTerrain beside the pavement. Does not allocate.
    simulation::SurfaceKind surface_at(const FieldPositionM& position) const;
};

/// Signed lateral offset from the primary runway, zero at single-runway fields.
inline double parallel_runway_m(const Airfield& field) {
    return field.length_m >= 2400.0 ? -380.0 * field.apron_side : 0.0;
}
AirportLayout airport_layout(const Airfield& airfield);

/// Where arresting cables lie across the runway, in metres along it from its middle: one behind each
/// threshold of a military airfield. Strips and civil airports have none.
std::vector<double> arresting_cables(const Airfield& airfield);

/// 9 for 90 degrees; 36 for north. `opposite` gives the other end's.
int runway_number(const Airfield& airfield, bool opposite = false);
/// "09" for 90 degrees; "36" for north. `opposite` gives the other end's.
/// At paired runways the primary is nearest the apron. L and R reverse on the reciprocal heading.
std::string runway_designator(const Airfield& airfield, bool opposite = false, bool parallel = false);

/// Taxiways and apron as a mesh at y = 0, +X to the right and -Z along the runway's heading. The runway has
/// its own mesh with shoulders of `runway_shoulder_m`, where this one begins.
core::MeshData taxiway_mesh(const AirportLayout& layout, double runway_shoulder_m);

/// The mown grass of an airport, at y = 0 in the same axes: around runway, taxiways and apron, and under the
/// approach lights. It also lies under the pavement.
core::MeshData grounds_mesh(const AirportLayout& layout);

/// A mesh on the Earth.
struct PlacedMesh {
    glm::dvec3 centre_ecef_m{0.0};
    core::MeshData mesh; ///< Positions are ECEF axes relative to the centre.
};

/// Bends a level mesh in the runway's axes onto the ground of the airfield, `raised_m` above it. The terrain
/// is level there for 2.5 km around. What is upright stays upright.
PlacedMesh place_on_field(const core::MeshData& flat, const Airfield& airfield, double raised_m);

} // namespace circuit::world

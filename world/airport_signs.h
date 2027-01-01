#pragma once

#include "engine/core/mesh_data.h"
#include "world/airport_layout.h"

#include <string>
#include <vector>

namespace circuit::world {

/// One board of a sign.
struct SignPanel {
    enum class Kind {
        kMandatory, ///< White on red: do not pass without clearance.
        kLocation,  ///< Yellow on black: where you are.
        kDirection, ///< Black on yellow, with an arrow: where the way leads.
    };
    enum class Arrow { kNone, kLeft, kRight };
    Kind kind = Kind::kLocation;
    std::string text;
    Arrow arrow = Arrow::kNone;
};

struct AirportSign {
    FieldPositionM position_m{0.0}; ///< The middle of the sign on the ground.
    /// Where a pilot reading it is heading, clockwise from the runway's heading.
    double heading_rad = 0.0;
    std::vector<SignPanel> panels; ///< From the reader's left to right.

    double width_m() const;
};

/// Signs at every holding position, before every exit of the runway, and before every turn from the parallel
/// taxiway to the runway. The parallel taxiway is A; the links are B to E along the runway's heading. Rules
/// and their sources: docs/reference/AIRPORT_SIGNS.md.
std::vector<AirportSign> airport_signs(const Airfield& airfield, const AirportLayout& layout);

/// Taxi lines, holding positions and stand numbers in yellow, for shaders/painted.mat, in the axes of
/// taxiway_mesh().
core::MeshData taxi_markings(const AirportLayout& layout);

/// The arresting cables of an airfield and the yellow discs that mark them on the runway.
void add_arresting_cables(core::MeshData& mesh, const Airfield& airfield);

/// Adds the boards for the same material and axes.
void add_signs(core::MeshData& mesh, const std::vector<AirportSign>& signs);

} // namespace circuit::world

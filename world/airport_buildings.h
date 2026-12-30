#pragma once

#include "engine/core/mesh_data.h"
#include "world/airport_layout.h"

#include <vector>

namespace circuit::world {

struct Building {
    enum class Kind { kHangar, kTower };
    Kind kind = Kind::kHangar;
    /// The ground it covers; its front faces the apron.
    FieldPositionM from_m{0.0};
    FieldPositionM to_m{0.0};
    double height_m = 0.0;
};

/// One hangar for every four stands in a row behind the apron, and the tower beside them, as laid out in
/// docs/reference/WORLD_GENERATION.md.
std::vector<Building> airport_buildings(const Airfield& airfield);

/// Adds them for shaders/painted.mat, in the axes of taxiway_mesh(). Hangars are numbered from 1.
void add_buildings(core::MeshData& mesh, const std::vector<Building>& buildings);

} // namespace circuit::world

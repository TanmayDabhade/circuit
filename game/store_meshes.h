#pragma once

#include "aircraft/stores.h"
#include "engine/core/mesh_data.h"

namespace circuit::game {

core::MeshData range_marker_mesh();

/// Everything that hangs on an F-16C, with its launchers and racks, as one mesh in body axes for
/// shaders/cockpit.mat. The pylons belong to the 3D model.
core::MeshData missile_mesh(const aircraft::StoreType& type);
core::MeshData store_mesh(const aircraft::Loadout& loadout);

} // namespace circuit::game

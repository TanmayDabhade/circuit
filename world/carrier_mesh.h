#pragma once

#include "engine/core/mesh_data.h"

namespace circuit::world {

/// The ship in its own axes (world/carrier.h), for shaders/painted.mat.
core::MeshData carrier_mesh();

/// The foam around and behind it in the same axes, for shaders/foam.mat.
core::MeshData carrier_wake();

/// Its deck lights and its optical landing system in the same axes, for shaders/light.mat.
core::MeshData carrier_lights();

} // namespace circuit::world

#pragma once

#include "engine/core/mesh_data.h"
#include "world/paint_mesh.h"

#include <array>
#include <functional>
#include <glm/vec3.hpp>

namespace circuit::world {

// What the meshes of all ships share. Axes of a ship: +X to starboard, +Y up from the water, -Z ahead, with
// the origin amidships.

/// The navy's haze grey and the black band at the water, by eye from photographs. Linear.
inline constexpr Paint kHazeGrey{0.26, 0.29, 0.31};
inline constexpr Paint kBootTop{0.015, 0.015, 0.017};

/// A flat surface whose front is turned towards `out`. Corners may coincide; nothing is added for one without
/// area.
void add_facing(core::MeshData& mesh, std::array<glm::dvec3, 4> corners, const glm::dvec3& out,
                const Paint& paint);

/// What the foam around and behind a ship follows from.
struct WakeShape {
    double length_m = 0.0; ///< Of the whole ship; the middle of it is the origin.
    double stern_m = 0.0;  ///< Where the water meets the stern, forward of the end of the ship.
    /// Half the beam at the water, by the distance from the stern.
    std::function<double(double forward_m)> half_beam_m;
    double reach_m = 0.0;       ///< How far behind it can be seen.
    double width_m = 0.0;       ///< Half the width right behind the stern.
    double fade_m = 0.0;        ///< The foam is down to a third after this way.
    double bow_wave_m = 0.0;    ///< How long the foam from the bow is.
    double bow_wave_from = 0.0; ///< Where it starts, behind the bow.
};

/// For shaders/foam.mat.
core::MeshData wake_mesh(const WakeShape& shape);

} // namespace circuit::world

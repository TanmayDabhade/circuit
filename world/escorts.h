#pragma once

#include "engine/core/mesh_data.h"
#include "world/carrier.h"
#include "world/field_frame.h"

#include <glm/vec2.hpp>
#include <optional>
#include <span>
#include <string_view>

namespace circuit::world {

/// The ships around the carrier: scenery that sails along on fixed stations. Numbers and their sources:
/// docs/reference/AIRCRAFT_CARRIER.md.

enum class EscortClass {
    kDestroyer, ///< After the Arleigh Burke class, Flight IIA.
    kCruiser,   ///< After the Ticonderoga class.
};

struct Escort {
    EscortClass kind = EscortClass::kDestroyer;
    std::string_view number; ///< On the bow.
    /// From the middle of the carrier, to starboard and ahead.
    glm::dvec2 station_m{0.0};
};
std::span<const Escort> escorts();

double escort_length_m(EscortClass kind);
/// At the widest place of the deck.
double escort_beam_m(EscortClass kind);

/// The axes of an escort, as those of the carrier: +X to starboard, +Y up from the water, -Z ahead.
FieldFrame escort_frame(const CarrierPose& carrier, const Escort& escort);

/// How high the ship stands above the water at a place in its axes, or nothing beside it.
std::optional<double> escort_height_m(EscortClass kind, double right_m, double back_m);

/// In the axes of the ship, for shaders/painted.mat, foam.mat and light.mat.
core::MeshData escort_mesh(const Escort& escort);
core::MeshData escort_wake(EscortClass kind);
core::MeshData escort_lights(EscortClass kind);

} // namespace circuit::world

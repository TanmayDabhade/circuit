#pragma once

#include "game/cockpit_layout.h"
#include "game/solid_builder.h"

#include <glm/vec2.hpp>
#include <span>
#include <vector>

namespace circuit::game {

// Pieces of a cockpit that more than one aircraft has. They are where the F-16C has them, around an eye at
// kPilotEyeBodyM; an aircraft that is built differently moves them.

inline constexpr double kCockpitFloorM = 0.25;

/// The edge of the canopy opening, and half the width that the fuselage leaves inside.
struct TubStation {
    double z_m;
    double sill_half_m;
    double sill_height_m;
    double wall_half_m;
};
/// Side walls from the edge of the opening down to the floor, the floor, and what is behind the seat.
void add_tub(SolidBuilder& solid, std::span<const TubStation> stations);
void add_console_bodies(SolidBuilder& solid);
/// The hood over an instrument panel with this outline on Surface::kMain, from its lower left corner over the
/// top to the right.
void add_glareshield(SolidBuilder& solid, const std::vector<glm::dvec2>& outline);
/// The rim of the glass and the arms that hold it.
void add_combiner(SolidBuilder& solid, const HudGlass& glass);
/// ACES II.
void add_seat(SolidBuilder& solid);
/// Box and column of the stick on the right console, with the armrest behind it.
void add_side_stick_box(SolidBuilder& solid);
void add_pedal_rails(SolidBuilder& solid);
/// Light from the sky hardly reaches the foot well. The renderer's shadows do not know that.
void darken_depths(core::MeshData& mesh);

} // namespace circuit::game

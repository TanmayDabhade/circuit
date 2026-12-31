#pragma once

#include "engine/core/image.h"
#include "engine/core/mesh_data.h"
#include "game/cockpit_layout.h"
#include "game/cockpit_readings.h"

#include <array>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace circuit::game {

/// The screens and counters of the cockpit, all on one picture: multifunction displays, data entry and pilot
/// fault displays, angle of attack and climb tapes, altimeter, fuel and fuel flow counters.
core::Image cockpit_displays(const CockpitReadings& readings, double local_time_h);
/// Where each part of that picture is in the cockpit, in body axes.
core::MeshData cockpit_display_faces();

/// A picture on a rectangle, whose corners go clockwise from the top left as the pilot sees it.
void add_picture(core::MeshData& mesh, const std::array<glm::dvec3, 4>& corners, glm::vec2 uv_from,
                 glm::vec2 uv_to);

/// What the head-up display shows to an eye at `eye_body_m`. Its symbols are as far away as the horizon: they
/// lie on the world behind the glass from wherever they are seen.
core::Image head_up_display(const CockpitReadings& readings, const glm::dvec3& eye_body_m,
                            const HudGlass& glass = hud_glass());
core::MeshData head_up_display_face(const HudGlass& glass = hud_glass());
/// Pixels of that picture, from its top left, where a direction in body axes crosses the glass.
glm::dvec2 on_head_up_display(const glm::dvec3& eye_body_m, const glm::dvec3& direction,
                              const HudGlass& glass = hud_glass());

} // namespace circuit::game

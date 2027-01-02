#pragma once

#include "engine/core/image.h"
#include "engine/core/mesh_data.h"
#include "game/cockpit_layout.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_readings.h"

#include <cstddef>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <span>
#include <string_view>

namespace circuit::game {

/// A button that chooses what a display shows.
struct PageKey {
    std::size_t item = 0;    ///< In CockpitDesign::items.
    std::size_t display = 0; ///< In CockpitDesign::first_pages.
    int page = 0;
};

/// The words on the panels beside the switches that do something besides moving. Empty for none.
struct SwitchLabels {
    std::string_view engine;
    std::string_view parking_brake;
    std::string_view panel_lights;
    std::string_view flaps{};
};

/// The cockpit of one type of aircraft. Everything is in body axes.
struct CockpitDesign {
    glm::dvec3 eye_body_m{0.0}; ///< Of the pilot, with the head at rest.
    HudGlass hud;
    bool has_helmet_display = false; ///< `hud` is in the visor and follows the head: helmet_motion().
    std::span<const CockpitItem> items;
    glm::dmat4 (*body_from_surface)(Surface) = nullptr;
    glm::dmat4 body_from_gear_hinge{1.0};
    std::span<const CockpitPart> parts; ///< Those that this cockpit has.
    core::MeshData (*structure)() = nullptr;
    core::MeshData (*part)(CockpitPart) = nullptr;
    PartPose (*part_pose)(CockpitPart, const CockpitReadings&, double local_time_h) = nullptr;
    core::MeshData (*display_faces)() = nullptr;
    /// `pages` has one entry for each of first_pages.
    core::Image (*displays)(const CockpitReadings&, double local_time_h,
                            std::span<const int> pages) = nullptr;
    std::span<const int> first_pages{};
    std::span<const PageKey> page_keys{};
    SwitchLabels labels{};
};

/// Of the F-16C for an aircraft without a cockpit of its own; such an aircraft cannot be flown in the game.
const CockpitDesign& cockpit_design(std::string_view aircraft_id);
const CockpitDesign& f16c_cockpit();
const CockpitDesign& f22a_cockpit();
const CockpitDesign& f18c_cockpit();
const CockpitDesign& f35a_cockpit();
const CockpitDesign& f15e_cockpit();

} // namespace circuit::game

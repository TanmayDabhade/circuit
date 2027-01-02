#pragma once

#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/cockpit_design.h"
#include "game/cockpit_light.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_readings.h"

#include <array>
#include <glm/mat4x4.hpp>
#include <optional>
#include <vector>

namespace circuit::game {

/// The solid cockpit in the picture: built from code, moved with the aircraft and its controls.
class Cockpit {
public:
    /// `renderer` and `design` must outlive the cockpit.
    static core::Result<Cockpit> load(rendering::Renderer& renderer, const core::ResourceStore& resources,
                                      const CockpitDesign& design);

    /// The aircraft is too small on the screen for anybody to see its cockpit, or it is large enough again.
    void set_visible(bool visible);
    core::Result<void> show_arm(bool armed);
    /// Once per drawn frame. `body_from_eye` is the pilot's eye, looking to -z, or nothing if the view is
    /// from outside, where the head-up display cannot be read. `elapsed_s` moves the switches and paces the
    /// displays.
    void update(const glm::dmat4& render_from_body, const CockpitReadings& readings, double local_time_h,
                const std::optional<glm::dmat4>& body_from_eye, double elapsed_s);

    /// Presses or turns a switch. It stays down until release().
    core::Result<void> press(std::size_t item);
    core::Result<void> release();
    /// Puts the switches that work something where that is commanded, whoever moved it.
    struct Commands {
        bool hook_down = false;
        bool engine_on = true;
        bool parking_brake = false;
    };
    core::Result<void> show(const Commands& commands);

private:
    Cockpit(rendering::Renderer& renderer, const CockpitDesign& design)
        : renderer_(&renderer), design_(&design), positions_(untouched(design)),
          working_(working_switches(design)), hook_(hook_switch(design)),
          pages_(design.first_pages.begin(), design.first_pages.end()) {}

    core::Result<void> rebuild_switches();

    rendering::Renderer* renderer_;
    const CockpitDesign* design_;
    rendering::MaterialId paint_{};
    rendering::MaterialId screens_{};
    rendering::MaterialId glass_{};
    rendering::GroundMeshId structure_{};
    rendering::GroundMeshId flat_{}; ///< What casts no shadow, of the structure.
    /// The switches, and their lettering, which casts no shadow.
    std::optional<std::array<rendering::GroundMeshId, 2>> switches_;
    std::vector<rendering::GroundMeshId> parts_; ///< In the order of the design.
    rendering::GroundMeshId screen_faces_{};
    rendering::GroundMeshId hud_face_{};
    std::optional<SkyLight> light_;
    SwitchPositions positions_;
    WorkingSwitches working_;
    std::optional<std::size_t> hook_;
    std::vector<int> pages_; ///< What each display shows.
    bool visible_ = true;
    bool powered_ = true;
    double until_displays_s_ = 0.0;
};

} // namespace circuit::game

#pragma once

#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_readings.h"

#include <array>
#include <glm/mat4x4.hpp>
#include <optional>

namespace circuit::game {

/// The solid cockpit in the picture: built from code, moved with the aircraft and its controls.
class Cockpit {
public:
    /// `renderer` must outlive the cockpit.
    static core::Result<Cockpit> load(rendering::Renderer& renderer, const core::ResourceStore& resources);

    /// The aircraft is too small on the screen for anybody to see its cockpit, or it is large enough again.
    void set_visible(bool visible);
    /// Once per drawn frame. `eye_body_m` is the pilot's eye, or nothing if the view is from outside, where
    /// the head-up display cannot be read. `elapsed_s` moves the switches and paces the displays.
    void update(const glm::dmat4& render_from_body, const CockpitReadings& readings, double local_time_h,
                const std::optional<glm::dvec3>& eye_body_m, double elapsed_s);

    /// Presses or turns a switch. It stays down until release().
    core::Result<void> press(std::size_t item);
    core::Result<void> release();

private:
    explicit Cockpit(rendering::Renderer& renderer) : renderer_(&renderer) {}

    core::Result<void> rebuild_switches();

    rendering::Renderer* renderer_;
    rendering::MaterialId paint_{};
    rendering::MaterialId screens_{};
    rendering::MaterialId glass_{};
    rendering::GroundMeshId structure_{};
    std::optional<rendering::GroundMeshId> switches_;
    std::array<rendering::GroundMeshId, kCockpitPartCount> parts_{};
    rendering::GroundMeshId screen_faces_{};
    rendering::GroundMeshId hud_face_{};
    SwitchPositions positions_;
    bool visible_ = true;
    double until_displays_s_ = 0.0;
};

} // namespace circuit::game

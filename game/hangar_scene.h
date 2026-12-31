#pragma once

#include "aircraft/stores.h"
#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/launch_screen.h"

#include <glm/mat4x4.hpp>
#include <optional>

namespace circuit::game {

/// The aircraft of the launch screen on a piece of concrete, with its stores. No airport and no terrain.
class HangarScene {
public:
    /// Takes about a second. `renderer` must outlive it.
    static core::Result<HangarScene> load(rendering::Renderer& renderer, const core::ResourceStore& resources,
                                          const AircraftChoice& aircraft);

    /// Before each frame. The stores are built again when the loadout changes.
    core::Result<void> update(const aircraft::Loadout& loadout, const LaunchScreen::Orbit& orbit);
    void set_visible(bool visible);

private:
    explicit HangarScene(rendering::Renderer& renderer) : renderer_(&renderer) {}

    rendering::Renderer* renderer_;
    rendering::ModelId model_{};
    rendering::MaterialId paint_{};
    rendering::GroundMeshId floor_{};
    glm::dmat4 render_from_body_{1.0};
    std::optional<aircraft::Loadout> loadout_;
    std::optional<rendering::GroundMeshId> stores_;
    bool visible_ = true;
};

/// Looks at the aircraft from an orbit around it.
rendering::CameraView hangar_camera(const LaunchScreen::Orbit& orbit);

} // namespace circuit::game

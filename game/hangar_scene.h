#pragma once

#include "aircraft/aircraft_definition.h"
#include "aircraft/stores.h"
#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/launch_screen.h"

#include <glm/mat4x4.hpp>
#include <optional>
#include <string>
#include <vector>

namespace circuit::game {

/// The aircraft of the launch screen on a piece of concrete, with its stores. No airport and no terrain.
class HangarScene {
public:
    /// `renderer` and `resources` must outlive it.
    static core::Result<HangarScene> load(rendering::Renderer& renderer,
                                          const core::ResourceStore& resources);

    /// Before each frame. An aircraft is loaded when it is first shown, which takes about a second, and
    /// stays. The stores are built again when the loadout changes.
    core::Result<void> update(const AircraftChoice& aircraft, const aircraft::Loadout& loadout,
                              const LaunchScreen::Orbit& orbit);
    void set_visible(bool visible);

private:
    struct Parked {
        std::string id;
        rendering::ModelId model;
        glm::dmat4 render_from_body{1.0};
        double size = 1.0; ///< Compared with the F-16C.
        aircraft::ModelDefinition definition;
        std::vector<rendering::NodeId> bays;
        std::vector<rendering::GroundMeshId>
            cockpit; ///< Seat, panels and controls at rest; no live displays.
    };

    HangarScene(rendering::Renderer& renderer, const core::ResourceStore& resources)
        : renderer_(&renderer), resources_(&resources) {}

    core::Result<Parked> park(const std::string& id) const;
    void show(const Parked& parked, bool visible);
    core::Result<void> hang(const aircraft::Loadout& loadout);

    rendering::Renderer* renderer_;
    const core::ResourceStore* resources_;
    rendering::MaterialId paint_{};
    rendering::GroundMeshId floor_{};
    std::vector<Parked> parked_;
    std::size_t shown_ = 0; ///< In parked_, unless that is empty.
    std::optional<aircraft::Loadout> loadout_;
    std::optional<rendering::GroundMeshId> stores_;
    bool visible_ = true;
};

/// Looks at the aircraft from an orbit around it. `size` is that of the aircraft compared with the F-16C.
rendering::CameraView hangar_camera(const LaunchScreen::Orbit& orbit, double size = 1.0);

} // namespace circuit::game

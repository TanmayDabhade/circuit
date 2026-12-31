#pragma once

#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/map_tablet.h"

#include <array>
#include <cstddef>
#include <glm/vec2.hpp>

namespace circuit::game {

/// Shows a MapTablet over the picture.
class MapLayer {
public:
    /// `renderer` must outlive the layer. Overlays added later, such as the menu, cover it.
    static core::Result<MapLayer> load(rendering::Renderer& renderer, const core::ResourceStore& resources);

    /// Once per frame. Shows the tablet while it is open. `symbols_now`: whether aircraft may have moved.
    void update(glm::uvec2 window_px, MapTablet& tablet, bool symbols_now);

private:
    explicit MapLayer(rendering::Renderer& renderer) : renderer_(&renderer) {}

    rendering::Renderer* renderer_;
    rendering::OverlayId chart_{};
    rendering::OverlayId readout_{};
    std::array<rendering::OverlayId, 16> symbols_{}; ///< The own aircraft and the first others.
    bool shown_ = false;
};

} // namespace circuit::game

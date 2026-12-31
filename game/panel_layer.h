#pragma once

#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/ui_panel.h"

#include <cstddef>
#include <vector>

namespace circuit::game {

/// Shows panels over the picture. Paints only those that changed.
class PanelLayer {
public:
    /// For up to `count` panels. `renderer` must outlive the layer.
    static core::Result<PanelLayer> load(rendering::Renderer& renderer, const core::ResourceStore& resources,
                                         std::size_t count);

    /// Once per frame.
    void update(const std::vector<UiPanel>& panels);

private:
    explicit PanelLayer(rendering::Renderer& renderer) : renderer_(&renderer) {}

    rendering::Renderer* renderer_;
    std::vector<rendering::OverlayId> overlays_;
    std::vector<UiPanel> shown_;
};

} // namespace circuit::game

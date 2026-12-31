#include "game/panel_layer.h"

#include <algorithm>

namespace circuit::game {

core::Result<PanelLayer> PanelLayer::load(rendering::Renderer& renderer, const core::ResourceStore& resources,
                                          std::size_t count) {
    const auto material = renderer.load_material(resources.path("shaders/overlay.filamat"));
    if (!material) {
        return material.error();
    }
    PanelLayer layer(renderer);
    layer.shown_.resize(count);
    layer.overlays_.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto added = renderer.add_overlay(material.value());
        if (!added) {
            return added.error();
        }
        layer.overlays_.push_back(added.value());
    }
    return layer;
}

void PanelLayer::update(const std::vector<UiPanel>& panels) {
    for (std::size_t i = 0; i < std::min(panels.size(), shown_.size()); ++i) {
        if (panels[i] == shown_[i]) {
            continue;
        }
        shown_[i] = panels[i];
        if (panels[i].elements.empty()) {
            renderer_->hide_overlay(overlays_[i]);
        } else {
            renderer_->set_overlay(overlays_[i], paint(panels[i]), panels[i].left_top_px);
        }
    }
}

} // namespace circuit::game

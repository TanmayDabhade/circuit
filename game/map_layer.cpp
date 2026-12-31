#include "game/map_layer.h"

namespace circuit::game {

core::Result<MapLayer> MapLayer::load(rendering::Renderer& renderer, const core::ResourceStore& resources) {
    const auto material = renderer.load_material(resources.path("shaders/overlay.filamat"));
    if (!material) {
        return material.error();
    }
    MapLayer layer(renderer);
    const auto add = [&](rendering::OverlayId& overlay) -> core::Result<void> {
        const auto added = renderer.add_overlay(material.value());
        if (!added) {
            return added.error();
        }
        overlay = added.value();
        return {};
    };
    for (rendering::OverlayId* const overlay : {&layer.chart_, &layer.readout_}) {
        if (const auto added = add(*overlay); !added) {
            return added.error();
        }
    }
    for (rendering::OverlayId& overlay : layer.symbols_) {
        if (const auto added = add(overlay); !added) {
            return added.error();
        }
    }
    return layer;
}

void MapLayer::update(glm::uvec2 window_px, MapTablet& tablet, bool symbols_now) {
    if (!tablet.is_open()) {
        if (shown_) {
            renderer_->hide_overlay(chart_);
            renderer_->hide_overlay(readout_);
            for (const rendering::OverlayId overlay : symbols_) {
                renderer_->hide_overlay(overlay);
            }
        }
        shown_ = false;
        return;
    }
    shown_ = true;
    const auto chart = tablet.chart(window_px);
    if (chart) {
        renderer_->set_overlay(chart_, chart->image, chart->left_top_px);
    }
    if (const auto readout = tablet.readout(window_px)) {
        renderer_->set_overlay(readout_, readout->image, readout->left_top_px);
    }
    if (chart || symbols_now) {
        const auto parts = tablet.symbols(window_px);
        for (std::size_t i = 0; i < symbols_.size(); ++i) {
            if (i < parts.size()) {
                renderer_->set_overlay(symbols_.at(i), parts[i].image, parts[i].left_top_px);
            } else {
                renderer_->hide_overlay(symbols_.at(i));
            }
        }
    }
}

} // namespace circuit::game

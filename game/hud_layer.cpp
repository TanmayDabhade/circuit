#include "game/hud_layer.h"

#include <cmath>

namespace circuit::game {
namespace {

bool reads_the_same(const Instruments& a, const Instruments& b) {
    return std::lround(a.speed_kt) == std::lround(b.speed_kt) &&
           std::lround(a.altitude_ft) == std::lround(b.altitude_ft) && a.heading_deg == b.heading_deg;
}

} // namespace

core::Result<HudLayer> HudLayer::load(rendering::Renderer& renderer, const core::ResourceStore& resources) {
    const auto material = renderer.load_material(resources.path("shaders/overlay.filamat"));
    if (!material) {
        return material.error();
    }
    HudLayer layer(renderer);
    for (rendering::OverlayId* const overlay : {&layer.readout_overlay_, &layer.message_overlay_,
                                                &layer.statistics_overlay_, &layer.menu_overlay_}) {
        const auto added = renderer.add_overlay(material.value());
        if (!added) {
            return added.error();
        }
        *overlay = added.value();
    }
    return layer;
}

void HudLayer::show_readout(const Instruments& now) {
    readout_changed_ = readout_changed_ || !readout_ || !reads_the_same(*readout_, now);
    readout_ = now;
}

void HudLayer::show_message(std::string_view message, bool urgent) {
    message_changed_ = message_changed_ || message != message_ || urgent != urgent_;
    message_ = message;
    urgent_ = urgent;
}

void HudLayer::show_statistics(const std::optional<FrameStatistics::Summary>& now) {
    statistics_changed_ = true;
    statistics_ = now;
}

void HudLayer::update(glm::uvec2 window_px, Menu& menu) {
    const bool resized = window_px != window_px_;
    window_px_ = window_px;
    const int edge = static_cast<int>(hud_capital_px(window_px));
    const int across = static_cast<int>(window_px.x);
    if (readout_ && (readout_changed_ || resized)) {
        renderer_->set_overlay(readout_overlay_, readout_image(*readout_, window_px), {edge, edge});
    }
    if (message_changed_ || resized) {
        if (message_.empty()) {
            renderer_->hide_overlay(message_overlay_);
        } else {
            const core::Image image = message_image(message_, urgent_, window_px);
            renderer_->set_overlay(message_overlay_, image,
                                   {(across - static_cast<int>(image.width)) / 2, edge});
        }
    }
    if (statistics_changed_ || resized) {
        if (!statistics_) {
            renderer_->hide_overlay(statistics_overlay_);
        } else {
            const core::Image image = statistics_image(*statistics_, window_px);
            renderer_->set_overlay(statistics_overlay_, image,
                                   {across - static_cast<int>(image.width) - edge, edge});
        }
    }
    if (menu.is_open() && (menu.changed() || resized || !menu_shown_)) {
        renderer_->set_overlay(menu_overlay_, menu.image(window_px), menu.left_top_px(window_px));
    } else if (!menu.is_open() && menu_shown_) {
        renderer_->hide_overlay(menu_overlay_);
    }
    menu_shown_ = menu.is_open();
    readout_changed_ = message_changed_ = statistics_changed_ = false;
}

} // namespace circuit::game

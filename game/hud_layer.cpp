#include "game/hud_layer.h"
#include "game/airfield_scene.h"
#include "game/text_canvas.h"
#include <glm/matrix.hpp>

#include <cmath>
#include <utility>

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
    for (rendering::OverlayId* const overlay :
         {&layer.target_overlay_, &layer.missile_overlay_, &layer.readout_overlay_, &layer.message_overlay_,
          &layer.statistics_overlay_, &layer.menu_overlay_}) {
        const auto added = renderer.add_overlay(material.value());
        if (!added) {
            return added.error();
        }
        *overlay = added.value();
    }
    return layer;
}

void HudLayer::show_combat(const AirfieldScene& scene, const rendering::CameraView& camera, bool enabled) {
    const auto& combat = scene.combat();
    const auto mark = [&](rendering::OverlayId id, const glm::dvec3& position, bool projectile) {
        const auto eye =
            glm::inverse(camera.render_from_camera) * glm::dvec4(scene.combat_position(position), 1);
        if (eye.z >= -camera.near_m) {
            renderer_->hide_overlay(id);
            return;
        }
        const double scale = 0.5 * window_px_.y / (-eye.z * std::tan(camera.vertical_fov_rad / 2));
        const double x = window_px_.x * .5 + scale * eye.x;
        const double y = window_px_.y * .5 - scale * eye.y;
        if (x < 0 || x >= window_px_.x || y < 0 || y >= window_px_.y) {
            renderer_->hide_overlay(id);
            return;
        }
        TextCanvas tile({72, 72});
        const glm::vec2 centre(36, 36);
        const TextColor amber{1, .72F, .16F, 1};
        const TextColor green{.27F, 1, .52F, 1};
        if (projectile && combat.ground_target()) {
            tile.circle(centre, 5, 2, {1, 1, 1, 1});
        } else if (projectile) {
            tile.disc(centre, 7, {1, .4F, .05F, .55F});
            tile.disc(centre, 3, {1, 1, .8F, 1});
        } else if (combat.flash() > 0) {
            const auto radius = static_cast<float>(combat.flash());
            tile.disc(centre, radius, amber);
            tile.disc(centre, radius * .62F, {1, 1, .9F, 1});
            tile.circle(centre, 35 - radius, 2, amber);
        } else {
            const auto color = combat.locked() ? green : amber;
            for (float dx : {-1.F, 1.F})
                for (float dy : {-1.F, 1.F}) {
                    const auto corner = centre + glm::vec2(20 * dx, 20 * dy);
                    tile.line(corner, corner - glm::vec2(10 * dx, 0), 2, color);
                    tile.line(corner, corner - glm::vec2(0, 10 * dy), 2, color);
                }
            if (combat.ground_target()) {
                tile.line(centre - glm::vec2(10, 0), centre + glm::vec2(10, 0), 2, color);
                tile.line(centre - glm::vec2(0, 10), centre + glm::vec2(0, 10), 2, color);
            }
            if (combat.locked())
                tile.circle(centre, 29, 2, green);
        }
        renderer_->set_overlay(id, tile.image(), {static_cast<int>(x) - 36, static_cast<int>(y) - 36});
    };
    if (enabled && (combat.target_visible() || combat.flash() > 0))
        mark(target_overlay_, combat.target, false);
    else
        renderer_->hide_overlay(target_overlay_);
    if (enabled && combat.flying())
        mark(missile_overlay_, combat.missile, true);
    else
        renderer_->hide_overlay(missile_overlay_);
}

void HudLayer::show_readout(const Instruments& now) {
    readout_changed_ = readout_changed_ || !readout_ || !reads_the_same(*readout_, now);
    readout_ = now;
}

void HudLayer::show_radar(std::optional<core::Image> image) {
    radar_changed_ = image || radar_;
    readout_changed_ = readout_changed_ || (radar_ && !image);
    radar_ = std::move(image);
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
    if (const auto& radar = radar_) {
        if (radar_changed_ || resized) {
            renderer_->set_overlay(readout_overlay_, *radar, {edge, edge});
        }
    } else if (readout_ && (readout_changed_ || resized)) {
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
    readout_changed_ = radar_changed_ = message_changed_ = statistics_changed_ = false;
}

} // namespace circuit::game

#pragma once

#include "engine/core/image.h"
#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/hud.h"
#include "game/menu.h"

#include <glm/vec2.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace circuit::game {
class AirfieldScene;

/// The text over the picture: a message at the top, the readout on its left and frame times on its right, and
/// the menu in the middle.
/// Each is drawn again only when its text or the window changes.
class HudLayer {
public:
    /// `renderer` must outlive the layer.
    static core::Result<HudLayer> load(rendering::Renderer& renderer, const core::ResourceStore& resources);

    void show_combat(const AirfieldScene& scene, const rendering::CameraView& camera, bool enabled);
    void show_readout(const Instruments& now);
    /// The round map, in place of the readout. Nothing brings the readout back.
    void show_radar(std::optional<core::Image> image);
    /// Empty hides it.
    void show_message(std::string_view message, bool urgent);
    /// Nothing hides them.
    void show_statistics(const std::optional<FrameStatistics::Summary>& now);

    /// Once per frame, after the others. Shows the menu while it is open.
    void update(glm::uvec2 window_px, Menu& menu);

private:
    explicit HudLayer(rendering::Renderer& renderer) : renderer_(&renderer) {}

    rendering::Renderer* renderer_;
    glm::uvec2 window_px_{0};
    std::optional<Instruments> readout_;
    std::optional<core::Image> radar_;
    std::string message_;
    bool urgent_ = false;
    std::optional<FrameStatistics::Summary> statistics_;
    rendering::OverlayId readout_overlay_{};
    rendering::OverlayId message_overlay_{};
    rendering::OverlayId statistics_overlay_{};
    rendering::OverlayId target_overlay_{};
    rendering::OverlayId missile_overlay_{};
    rendering::OverlayId menu_overlay_{};
    bool menu_shown_ = false;
    bool readout_changed_ = false;
    bool radar_changed_ = false;
    bool message_changed_ = false;
    bool statistics_changed_ = false;
};

} // namespace circuit::game

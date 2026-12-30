#pragma once

#include "engine/core/image.h"
#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/hud.h"

#include <glm/vec2.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace circuit::game {

/// The text over the picture: a message at the top, the readout on its left and frame times on its right.
/// Each is drawn again only when its text or the window changes.
class HudLayer {
public:
    /// `renderer` must outlive the layer.
    static core::Result<HudLayer> load(rendering::Renderer& renderer, const core::ResourceStore& resources);

    void show_readout(const Instruments& now);
    /// Empty hides it.
    void show_message(std::string_view message, bool urgent);
    /// Nothing hides them.
    void show_statistics(const std::optional<FrameStatistics::Summary>& now);

    /// Once per frame, after the others.
    void update(glm::uvec2 window_px);

private:
    explicit HudLayer(rendering::Renderer& renderer) : renderer_(&renderer) {}

    rendering::Renderer* renderer_;
    glm::uvec2 window_px_{0};
    std::optional<Instruments> readout_;
    std::string message_;
    bool urgent_ = false;
    std::optional<FrameStatistics::Summary> statistics_;
    rendering::OverlayId readout_overlay_{};
    rendering::OverlayId message_overlay_{};
    rendering::OverlayId statistics_overlay_{};
    bool readout_changed_ = false;
    bool message_changed_ = false;
    bool statistics_changed_ = false;
};

} // namespace circuit::game

#pragma once

#include "engine/core/resource_store.h"
#include "engine/core/result.h"
#include "engine/rendering/renderer.h"
#include "game/air_effects.h"
#include "game/rain.h"

#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace circuit::game {

/// Draws what AirEffects finds.
class EffectsLayer {
public:
    /// The renderer must outlive it.
    static core::Result<EffectsLayer> load(rendering::Renderer& renderer,
                                           const core::ResourceStore& resources,
                                           const rendering::CloudLayer& clouds);

    /// Once per frame, after the aircraft are placed. `elapsed_s` is 0 while the game is paused.
    void update(double elapsed_s, std::span<const AirEffects::Jet> jets,
                const std::optional<glm::dvec3>& missile_ecef_m, const simulation::LocalFrame& frame,
                double camera_height_m);
    /// The drops, if `amount` is above 0, and none nearer to the camera than `nearest_m`. `wind_m_s` is
    /// local.
    void update_rain(double elapsed_s, double amount, const glm::dvec3& wind_m_s,
                     const glm::dvec3& eye_ecef_m, const simulation::LocalFrame& frame, double nearest_m);

private:
    EffectsLayer(rendering::Renderer& renderer, const rendering::CloudLayer& clouds)
        : renderer_(&renderer), clouds_(clouds), rain_(drops(renderer.quality())) {}
    static std::size_t drops(rendering::GraphicsQuality quality);

    enum Part { kTrails, kContrails, kFlames, kWingMist, kShockCones, kRain, kParts };
    rendering::Renderer* renderer_;
    rendering::CloudLayer clouds_;
    std::array<rendering::EffectId, kParts> parts_{};
    AirEffects effects_;
    Rain rain_;
};

} // namespace circuit::game

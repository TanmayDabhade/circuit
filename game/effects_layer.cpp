#include "game/effects_layer.h"

#include <cstddef>

namespace circuit::game {

core::Result<EffectsLayer> EffectsLayer::load(rendering::Renderer& renderer,
                                              const core::ResourceStore& resources,
                                              const rendering::CloudLayer& clouds) {
    EffectsLayer layer(renderer, clouds);
    constexpr std::array<const char*, kParts> kMaterials{"shaders/trail.filamat", "shaders/trail.filamat",
                                                         "shaders/flame.filamat", "shaders/wing_mist.filamat",
                                                         "shaders/shock_cone.filamat"};
    std::optional<rendering::MaterialId> before;
    for (std::size_t part = 0; part < kParts; ++part) {
        if (part != kContrails) { // They share the material of the trails.
            const auto material = renderer.load_material(resources.path(kMaterials.at(part)));
            if (!material) {
                return material.error();
            }
            before = material.value();
        }
        layer.parts_.at(part) = renderer.add_effect(*before);
    }
    return layer;
}

void EffectsLayer::update(double elapsed_s, std::span<const AirEffects::Jet> jets,
                          const std::optional<glm::dvec3>& missile_ecef_m,
                          const simulation::LocalFrame& frame, double camera_height_m) {
    effects_.update(elapsed_s, jets, missile_ecef_m, clouds_);
    const AirEffects::Meshes meshes = effects_.meshes(jets, frame);
    renderer_->set_effect(parts_[kTrails], meshes.trails);
    // They form far above the clouds.
    renderer_->set_effect(parts_[kContrails], meshes.contrails, camera_height_m < clouds_.top_m);
    renderer_->set_effect(parts_[kFlames], meshes.flames);
    renderer_->set_effect(parts_[kWingMist], meshes.wing_mist);
    renderer_->set_effect(parts_[kShockCones], meshes.shock_cones);
    renderer_->set_flame_lights(meshes.lights);
}

} // namespace circuit::game

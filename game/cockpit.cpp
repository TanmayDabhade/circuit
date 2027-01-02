#include "game/cockpit.h"

#include "game/cockpit_displays.h"

#include <array>
#include <cstdint>

namespace circuit::game {
namespace {

/// Twelve times a second, like the real ones, is as often as anybody reads them.
constexpr double kDisplayPeriodS = 1.0 / 12.0;
/// Shadows in corners are softer than this.
constexpr float kLightEdgeM = 0.05F;

} // namespace

core::Result<Cockpit> Cockpit::load(rendering::Renderer& renderer, const core::ResourceStore& resources,
                                    const CockpitDesign& design) {
    Cockpit cockpit(renderer, design);
    // The displays need a material each: a picture belongs to a material.
    for (const auto& [material, file] : {std::pair{&cockpit.paint_, "shaders/cockpit.filamat"},
                                         std::pair{&cockpit.screens_, "shaders/display.filamat"},
                                         std::pair{&cockpit.glass_, "shaders/display.filamat"}}) {
        const auto loaded = renderer.load_material(resources.path(file));
        if (!loaded) {
            return loaded.error();
        }
        *material = loaded.value();
    }
    const auto add = [&](const core::MeshData& mesh, rendering::MaterialId material,
                         rendering::GroundMeshId& id, bool casts_shadow = false) -> core::Result<void> {
        const auto added = renderer.add_ground_mesh(mesh, material, casts_shadow);
        if (!added) {
            return added.error();
        }
        id = added.value();
        return {};
    };
    const core::MeshData structure = design.structure();
    cockpit.light_.emplace(std::array<const core::MeshData*, 1>{&structure});
    auto [solid, flat] = separated(structure);
    for (core::MeshData* const mesh : {&solid, &flat}) {
        *mesh = divided(*mesh, kLightEdgeM);
        cockpit.light_->shade(*mesh);
    }
    if (const auto added = add(solid, cockpit.paint_, cockpit.structure_, true); !added) {
        return added.error();
    }
    if (const auto added = add(flat, cockpit.paint_, cockpit.flat_); !added) {
        return added.error();
    }
    for (const CockpitPart part : design.parts) {
        core::MeshData mesh = design.part(part);
        cockpit.light_->shade(mesh);
        if (const auto added = add(mesh, cockpit.paint_, cockpit.parts_.emplace_back(), true); !added) {
            return added.error();
        }
    }
    if (const auto added = add(design.display_faces(), cockpit.screens_, cockpit.screen_faces_); !added) {
        return added.error();
    }
    if (const auto added = add(head_up_display_face(design.hud), cockpit.glass_, cockpit.hud_face_); !added) {
        return added.error();
    }
    // Before the first update() there must be some picture.
    renderer.set_picture(cockpit.screens_, design.displays({}, 0.0, cockpit.pages_));
    renderer.set_picture(cockpit.glass_, head_up_display({}, design.eye_body_m, design.hud));
    if (const auto built = cockpit.rebuild_switches(); !built) {
        return built.error();
    }
    return cockpit;
}

core::Result<void> Cockpit::rebuild_switches() {
    core::MeshData mesh = cockpit_switches(*design_, positions_);
    light_->shade(mesh);
    const auto [solid, flat] = separated(mesh);
    const auto added = renderer_->add_ground_mesh(solid, paint_, true);
    if (!added) {
        return added.error();
    }
    const auto added_flat = renderer_->add_ground_mesh(flat, paint_);
    if (!added_flat) {
        renderer_->remove_ground_mesh(added.value());
        return added_flat.error();
    }
    if (switches_) {
        renderer_->remove_ground_mesh(switches_->at(0));
        renderer_->remove_ground_mesh(switches_->at(1));
    }
    switches_ = {added.value(), added_flat.value()};
    for (const rendering::GroundMeshId id : *switches_) {
        renderer_->set_ground_visible(id, visible_);
    }
    return {};
}

core::Result<void> Cockpit::show_arm(bool armed) {
    for (std::size_t i = 0; i < design_->items.size(); ++i) {
        if (design_->items[i].master_arm && positions_.clicks.at(i) != static_cast<int>(armed)) {
            positions_.clicks.at(i) = static_cast<int>(armed);
            return rebuild_switches();
        }
    }
    return {};
}

core::Result<void> Cockpit::press(std::size_t item) {
    ++positions_.clicks.at(item);
    positions_.held = item;
    for (const PageKey& key : design_->page_keys) {
        if (key.item == item) {
            pages_.at(key.display) = key.page;
            until_displays_s_ = 0.0;
        }
    }
    if (item == working_.panel_lights) {
        renderer_->set_lettering_light(paint_, panel_light(positions_.clicks.at(item)));
    }
    return rebuild_switches();
}

core::Result<void> Cockpit::release() {
    if (!positions_.held) {
        return {};
    }
    positions_.held.reset();
    return rebuild_switches();
}

core::Result<void> Cockpit::show(const Commands& commands) {
    bool changed = false;
    const auto put = [&](const std::optional<std::size_t>& item, bool moved) {
        if (item && (positions_.clicks.at(*item) % 2 == 1) != moved) {
            ++positions_.clicks.at(*item);
            changed = true;
        }
    };
    put(hook_, commands.hook_down);
    put(working_.engine, !commands.engine_on);
    put(working_.parking_brake, commands.parking_brake);
    return changed ? rebuild_switches() : core::Result<void>{};
}

void Cockpit::set_visible(bool visible) {
    visible_ = visible;
    renderer_->set_ground_visible(structure_, visible);
    renderer_->set_ground_visible(flat_, visible);
    for (const rendering::GroundMeshId id : *switches_) {
        renderer_->set_ground_visible(id, visible);
    }
    renderer_->set_ground_visible(screen_faces_, visible);
}

void Cockpit::update(const glm::dmat4& render_from_body, const CockpitReadings& readings, double local_time_h,
                     const std::optional<glm::dmat4>& body_from_eye, double elapsed_s) {
    for (std::size_t i = 0; i < parts_.size(); ++i) {
        const PartPose pose = design_->part_pose(design_->parts[i], readings, local_time_h);
        renderer_->set_ground_visible(parts_.at(i), visible_ && pose.visible);
        if (visible_) {
            renderer_->set_ground_transform(parts_.at(i), render_from_body * pose.motion);
        }
    }
    renderer_->set_ground_visible(hud_face_,
                                  visible_ && readings.powered && body_from_eye &&
                                      (!design_->has_helmet_display || helmet_shows(*body_from_eye)));
    if (!visible_) {
        return;
    }
    for (const rendering::GroundMeshId mesh :
         {structure_, flat_, switches_->at(0), switches_->at(1), screen_faces_}) {
        renderer_->set_ground_transform(mesh, render_from_body);
    }
    if (!body_from_eye) {
        return; // Nobody reads them from outside.
    }
    const glm::dmat4 moved_by =
        design_->has_helmet_display ? helmet_motion(*body_from_eye, design_->eye_body_m) : glm::dmat4(1.0);
    renderer_->set_ground_transform(hud_face_, render_from_body * moved_by);
    renderer_->set_picture(glass_, head_up_display(readings, glm::dvec3((*body_from_eye)[3]),
                                                   moved(design_->hud, moved_by), glm::dmat3(moved_by)));
    until_displays_s_ = powered_ == readings.powered ? until_displays_s_ - elapsed_s : 0.0;
    powered_ = readings.powered;
    if (until_displays_s_ <= 0.0) {
        until_displays_s_ = kDisplayPeriodS;
        core::Image picture = design_->displays(readings, local_time_h, pages_);
        if (!powered_) {
            for (std::size_t i = 0; i < picture.rgba.size(); ++i) {
                picture.rgba[i] = i % 4 == 3 ? std::uint8_t{255} : std::uint8_t{0};
            }
        }
        renderer_->set_picture(screens_, picture);
    }
}

} // namespace circuit::game

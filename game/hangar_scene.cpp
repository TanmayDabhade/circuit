#include "game/hangar_scene.h"

#include "aircraft/model_pose.h"
#include "game/cockpit_design.h"
#include "game/cockpit_mesh.h"
#include "game/store_meshes.h"

#include <algorithm>
#include <cmath>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <utility>

namespace circuit::game {
namespace {

/// Slabs of concrete around the aircraft and grass as far as one can see. The colours are linear.
core::MeshData floor_mesh() {
    core::MeshData mesh;
    const auto quad = [&mesh](glm::vec2 from, glm::vec2 to, float height, glm::u8vec4 color) {
        const auto first = static_cast<std::uint32_t>(mesh.positions.size());
        for (const glm::vec2 corner : {from, glm::vec2(from.x, to.y), to, glm::vec2(to.x, from.y)}) {
            mesh.positions.emplace_back(corner.x, height, corner.y);
            mesh.normals.emplace_back(0.0F, 1.0F, 0.0F);
            mesh.uvs.emplace_back(0.0F);
            mesh.colors.push_back(color);
        }
        for (const std::uint32_t index : {0U, 1U, 2U, 0U, 2U, 3U}) {
            mesh.indices.push_back(first + index);
        }
    };
    constexpr float kSlabM = 7.5F;
    constexpr int kSlabs = 8; // To each side.
    constexpr float kJointM = 0.04F;
    constexpr float kFieldM = 6'000.0F;
    quad(glm::vec2(-kFieldM), glm::vec2(kFieldM), -0.10F, {38, 48, 22, 0});
    quad(glm::vec2(-kSlabM * kSlabs), glm::vec2(kSlabM * kSlabs), -0.02F, {28, 28, 27, 0});
    for (int row = -kSlabs; row < kSlabs; ++row) {
        for (int column = -kSlabs; column < kSlabs; ++column) {
            const glm::vec2 from = glm::vec2(column, row) * kSlabM + kJointM;
            const int shade = 74 + (row * 7 + column * 13 + 400) % 9;
            const auto grey = static_cast<std::uint8_t>(shade);
            quad(from, from + kSlabM - 2.0F * kJointM, 0.0F,
                 {grey, grey, static_cast<std::uint8_t>(shade - 4), 0});
        }
    }
    // The yellow line that it was parked on.
    quad({-0.08F, -kSlabM * kSlabs}, {0.08F, kSlabM * kSlabs}, 0.01F, {170, 110, 8, 0});
    return mesh;
}

} // namespace

core::Result<HangarScene> HangarScene::load(rendering::Renderer& renderer,
                                            const core::ResourceStore& resources) {
    // Mid-morning light, from the right and ahead of the aircraft, where the camera begins.
    renderer.set_sun(glm::normalize(glm::vec3(0.75F, 0.62F, -0.35F)));
    HangarScene scene(renderer, resources);
    const auto paint = renderer.load_material(resources.path("shaders/cockpit.filamat"));
    if (!paint) {
        return paint.error();
    }
    scene.paint_ = paint.value();
    const auto floor = renderer.add_ground_mesh(floor_mesh(), scene.paint_);
    if (!floor) {
        return floor.error();
    }
    scene.floor_ = floor.value();
    return scene;
}

core::Result<HangarScene::Parked> HangarScene::park(const std::string& id) const {
    const std::filesystem::path file = resources_->path("assets/aircraft/" + id + "/aircraft.cfg");
    auto definition = aircraft::load_aircraft_definition(file);
    if (!definition) {
        return definition.error();
    }
    const auto model = renderer_->load_model(file.parent_path() / definition.value().model.file);
    if (!model) {
        return model.error();
    }
    // Lengths differ about as the roots of the spans, which the configuration has: 9.44 m for the F-16C.
    const simulation::AeroParameters& wing = definition.value().configuration.aero;
    const double size = std::sqrt(std::sqrt(wing.area_m2 * wing.aspect_ratio) / 9.44);
    Parked parked{id, model.value(), glm::dmat4(1.0), size, std::move(definition.value().model), {}, {}};
    parked.render_from_body =
        glm::translate(parked.render_from_body, {0.0, definition.value().configuration.origin_height_m, 0.0});
    renderer_->set_model_transform(parked.model,
                                   parked.render_from_body * aircraft::body_from_model(parked.definition));
    for (const aircraft::BayPart& part : parked.definition.bays) {
        const auto node = renderer_->find_node(parked.model, part.node);
        if (!node) {
            return node.error();
        }
        parked.bays.push_back(node.value());
    }
    // Without these one looks through the canopy into an empty tub.
    const CockpitDesign& design = cockpit_design(id);
    const auto add = [&](const core::MeshData& mesh, const glm::dmat4& motion) -> core::Result<void> {
        const auto added = renderer_->add_ground_mesh(mesh, paint_);
        if (!added) {
            return added.error();
        }
        renderer_->set_ground_transform(added.value(), parked.render_from_body * motion);
        parked.cockpit.push_back(added.value());
        return {};
    };
    if (const auto added = add(design.structure(), glm::dmat4(1.0)); !added) {
        return added.error();
    }
    if (design.canopy != nullptr) {
        if (const auto added = add(design.canopy(), glm::dmat4(1.0)); !added) {
            return added.error();
        }
    }
    for (const CockpitPart part : {CockpitPart::kStick, CockpitPart::kThrottle}) {
        if (std::ranges::find(design.parts, part) == design.parts.end()) {
            continue;
        }
        if (const auto added = add(design.part(part), design.part_pose(part, {}, 0.0).motion); !added) {
            return added.error();
        }
    }
    return parked;
}

core::Result<void> HangarScene::update(const AircraftChoice& aircraft, const aircraft::Loadout& loadout,
                                       const LaunchScreen::Orbit& orbit) {
    if (parked_.empty() || parked_[shown_].id != aircraft.id) {
        if (!parked_.empty()) {
            show(parked_[shown_], false);
        }
        const auto known = std::ranges::find(parked_, aircraft.id, &Parked::id);
        shown_ = static_cast<std::size_t>(known - parked_.begin());
        if (known == parked_.end()) {
            auto parked = park(aircraft.id);
            if (!parked) {
                return parked.error();
            }
            parked_.push_back(std::move(parked).value());
        }
        show(parked_[shown_], visible_);
        loadout_.reset();
    }
    renderer_->set_camera(hangar_camera(orbit, parked_[shown_].size));
    return loadout == loadout_ ? core::Result<void>{} : hang(loadout);
}

core::Result<void> HangarScene::hang(const aircraft::Loadout& loadout) {
    loadout_ = loadout;
    // The bays stand open to show what is in them.
    const Parked& parked = parked_[shown_];
    bool open = false;
    for (std::size_t i = 0; i < loadout.station_count(); ++i) {
        open = open || (loadout.at(static_cast<aircraft::Station>(i)).type != nullptr &&
                        loadout.carriage().stations[i].mounting == aircraft::Mounting::kBay);
    }
    for (std::size_t i = 0; i < parked.bays.size(); ++i) {
        renderer_->set_node_motion(parked.bays[i],
                                   aircraft::bay_rotation(parked.definition.bays[i], open ? 1.0 : 0.0));
    }
    if (stores_) {
        renderer_->remove_ground_mesh(*stores_);
        stores_.reset();
    }
    const core::MeshData mesh = store_mesh(loadout);
    if (mesh.indices.empty()) {
        return {};
    }
    const auto added = renderer_->add_ground_mesh(mesh, paint_, true);
    if (!added) {
        return added.error();
    }
    stores_ = added.value();
    renderer_->set_ground_transform(*stores_, parked.render_from_body);
    renderer_->set_ground_visible(*stores_, visible_);
    return {};
}

void HangarScene::show(const Parked& parked, bool visible) {
    renderer_->set_model_visible(parked.model, visible);
    for (const rendering::GroundMeshId mesh : parked.cockpit) {
        renderer_->set_ground_visible(mesh, visible);
    }
}

void HangarScene::set_visible(bool visible) {
    if (visible == visible_) {
        return;
    }
    visible_ = visible;
    if (!parked_.empty()) {
        show(parked_[shown_], visible);
    }
    renderer_->set_ground_visible(floor_, visible);
    if (stores_) {
        renderer_->set_ground_visible(*stores_, visible);
    }
}

rendering::CameraView hangar_camera(const LaunchScreen::Orbit& orbit, double size) {
    // The nose points along -z.
    const glm::dvec3 middle(0.0, 1.9, 0.0);
    const double distance_m = orbit.distance_m * size;
    const double out = std::cos(orbit.pitch_rad) * distance_m;
    glm::dvec3 eye =
        middle + glm::dvec3(std::sin(orbit.yaw_rad) * out, std::sin(orbit.pitch_rad) * distance_m,
                            -std::cos(orbit.yaw_rad) * out);
    eye.y = std::max(eye.y, 0.6);
    rendering::CameraView view;
    view.render_from_camera = glm::inverse(glm::lookAt(eye, middle, glm::dvec3(0.0, 1.0, 0.0)));
    view.vertical_fov_rad = glm::radians(36.0);
    return view;
}

} // namespace circuit::game

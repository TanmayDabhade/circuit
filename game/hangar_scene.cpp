#include "game/hangar_scene.h"

#include "aircraft/aircraft_definition.h"
#include "aircraft/model_pose.h"
#include "game/store_meshes.h"

#include <cmath>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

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
                                            const core::ResourceStore& resources,
                                            const AircraftChoice& aircraft) {
    const std::filesystem::path file = resources.path("assets/aircraft/" + aircraft.id + "/aircraft.cfg");
    const auto definition = aircraft::load_aircraft_definition(file);
    if (!definition) {
        return definition.error();
    }
    // Mid-morning light, from the right and ahead of the aircraft, where the camera begins.
    renderer.set_sun(glm::normalize(glm::vec3(0.75F, 0.62F, -0.35F)));
    HangarScene scene(renderer);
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
    const auto model = renderer.load_model(file.parent_path() / definition.value().model.file);
    if (!model) {
        return model.error();
    }
    scene.model_ = model.value();
    scene.render_from_body_ =
        glm::translate(glm::dmat4(1.0), {0.0, definition.value().configuration.origin_height_m, 0.0});
    renderer.set_model_transform(scene.model_, scene.render_from_body_ *
                                                   aircraft::body_from_model(definition.value().model));
    return scene;
}

core::Result<void> HangarScene::update(const aircraft::Loadout& loadout, const LaunchScreen::Orbit& orbit) {
    renderer_->set_camera(hangar_camera(orbit));
    if (loadout == loadout_) {
        return {};
    }
    loadout_ = loadout;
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
    renderer_->set_ground_transform(*stores_, render_from_body_);
    renderer_->set_ground_visible(*stores_, visible_);
    return {};
}

void HangarScene::set_visible(bool visible) {
    if (visible == visible_) {
        return;
    }
    visible_ = visible;
    renderer_->set_model_visible(model_, visible);
    renderer_->set_ground_visible(floor_, visible);
    if (stores_) {
        renderer_->set_ground_visible(*stores_, visible);
    }
}

rendering::CameraView hangar_camera(const LaunchScreen::Orbit& orbit) {
    // The nose points along -z.
    const glm::dvec3 middle(0.0, 1.9, 0.0);
    const double out = std::cos(orbit.pitch_rad) * orbit.distance_m;
    glm::dvec3 eye =
        middle + glm::dvec3(std::sin(orbit.yaw_rad) * out, std::sin(orbit.pitch_rad) * orbit.distance_m,
                            -std::cos(orbit.yaw_rad) * out);
    eye.y = std::max(eye.y, 0.6);
    rendering::CameraView view;
    view.render_from_camera = glm::inverse(glm::lookAt(eye, middle, glm::dvec3(0.0, 1.0, 0.0)));
    view.vertical_fov_rad = glm::radians(36.0);
    return view;
}

} // namespace circuit::game

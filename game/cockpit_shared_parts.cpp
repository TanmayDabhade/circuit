#include "game/cockpit_paint.h"
#include "game/cockpit_panels.h"
#include "game/cockpit_pieces.h"

#include <array>
#include <glm/ext/matrix_transform.hpp>
#include <tuple>

namespace circuit::game {
namespace {

constexpr glm::dvec2 kGearHandleMm{-32.0, 262.0};
constexpr std::array<glm::dvec2, 3> kGearLightsMm{{{-85.0, 290.0}, {-98.0, 268.0}, {-72.0, 268.0}}};

/// One handle for each engine, side by side.
void add_throttles(SolidBuilder& solid) {
    for (const double x : {-0.448, -0.402}) {
        solid.set_frame(glm::translate(glm::dmat4(1.0), glm::dvec3(x, 0.486, -2.99)));
        solid.skin({ring({0.0, 0.0, 0.0}, {0.006, 0.0, 0.0}, {0.0, 0.0, 0.017}, 4.0),
                    ring({0.0, 0.045, 0.004}, {0.007, 0.0, 0.0}, {0.0, 0.0, 0.014}, 4.0)},
                   kMetal);
        solid.skin({ring({0.0, 0.040, 0.004}, {0.015, 0.0, 0.0}, {0.0, 0.0, 0.022}, 3.0),
                    ring({0.0, 0.060, 0.002}, {0.0205, 0.0, 0.0}, {0.0, 0.0, 0.032}, 3.0),
                    ring({0.0, 0.095, -0.004}, {0.0205, 0.0, 0.0}, {0.0, 0.0, 0.034}, 3.0),
                    ring({0.0, 0.112, -0.008}, {0.015, 0.0, 0.0}, {0.0, 0.0, 0.024}, 3.0)},
                   kDarkGray);
    }
    // Switches under the thumb and the fingers.
    solid.set_frame(glm::translate(glm::dmat4(1.0), glm::dvec3(-0.402, 0.486, -2.99)));
    for (const auto& [y, z, paint] : {std::tuple{0.094, -0.014, kKnobGray}, std::tuple{0.088, 0.006, kMetal},
                                      std::tuple{0.072, -0.006, kRed}}) {
        solid.rod({{0.018, y, z}, {0.027, y, z}}, 0.0052, paint, 14);
    }
}

} // namespace

glm::dmat4 glass_gear_hinge() {
    return glm::translate(body_from_surface(Surface::kLeftAux), glm::dvec3(kGearHandleMm * 0.001, -0.012));
}

core::MeshData moved(core::MeshData mesh, const glm::dmat4& by) {
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        mesh.positions[i] = glm::vec3(by * glm::dvec4(glm::dvec3(mesh.positions[i]), 1.0));
        mesh.normals[i] = glm::vec3(glm::dmat3(by) * glm::dvec3(mesh.normals[i]));
    }
    return mesh;
}

PartPose moved(PartPose pose, const glm::dmat4& by) {
    pose.motion = by * pose.motion * glm::inverse(by);
    return pose;
}

void add_deck(SolidBuilder& solid, std::span<const DeckStation> stations) {
    solid.set_frame(glm::dmat4(1.0));
    for (std::size_t i = 0; i + 1 < stations.size(); ++i) {
        const DeckStation& near = stations[i];
        const DeckStation& far = stations[i + 1];
        for (const double side : {-1.0, 1.0}) {
            solid.skin(
                {{{0.0, near.middle_height_m, near.z_m}, {side * near.half_m, near.edge_height_m, near.z_m}},
                 {{0.0, far.middle_height_m, far.z_m}, {side * far.half_m, far.edge_height_m, far.z_m}}},
                kGlareshield, false);
        }
    }
}

void add_throttle_rail(SolidBuilder& solid) {
    solid.set_frame(glm::dmat4(1.0));
    solid.box({-0.475, 0.48, -3.13}, {-0.375, 0.486, -2.85}, kDarkGray);
}

void add_gear_guide(SolidBuilder& solid) {
    solid.set_frame(body_from_surface(Surface::kLeftAux));
    solid.box({(kGearHandleMm - glm::dvec2(5.0, 33.0)) * 0.001, 0.002},
              {(kGearHandleMm + glm::dvec2(5.0, 33.0)) * 0.001, 0.0032}, kBlack);
    for (const glm::dvec2& light : kGearLightsMm) {
        solid.cylinder(light * 0.001, 0.0, 0.004, 0.0065, 0.006, kBlack);
    }
}

core::MeshData glass_part(CockpitPart part) {
    SolidBuilder solid;
    switch (part) {
    case CockpitPart::kThrottle:
        add_throttles(solid);
        return solid.take();
    case CockpitPart::kGearHandle:
    case CockpitPart::kGearHandleLight:
        // From where it is in the F-16C.
        return moved(cockpit_part(part), glass_gear_hinge() * glm::inverse(f16c_gear_hinge()));
    case CockpitPart::kGearLights:
        solid.set_frame(body_from_surface(Surface::kLeftAux));
        for (const glm::dvec2& light : kGearLightsMm) {
            solid.cylinder(light * 0.001, 0.004, 0.0055, 0.0048, 0.0036, paint_from(0x30F050, kLampGlow));
        }
        return solid.take();
    default:
        return cockpit_part(part);
    }
}

PartPose glass_part_pose(CockpitPart part, const CockpitReadings& readings, double local_time_h) {
    const PartPose found = cockpit_part_pose(part, readings, local_time_h);
    const bool handle = part == CockpitPart::kGearHandle || part == CockpitPart::kGearHandleLight;
    return handle ? moved(found, glass_gear_hinge() * glm::inverse(f16c_gear_hinge())) : found;
}

} // namespace circuit::game

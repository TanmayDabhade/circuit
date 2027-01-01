#include "game/cockpit_grips.h"
#include "game/cockpit_paint.h"
#include "game/cockpit_panels.h"
#include "game/cockpit_pieces.h"
#include "game/solid_builder.h"

#include <array>
#include <glm/ext/matrix_transform.hpp>
#include <glm/trigonometric.hpp>
#include <utility>
#include <vector>

namespace circuit::game {
namespace {

constexpr glm::dvec2 kGearHandleMm{-32.0, 262.0};
constexpr std::array<glm::dvec2, 3> kGearLightsMm{{{-85.0, 290.0}, {-98.0, 268.0}, {-72.0, 268.0}}};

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

void add_throttle_rail(SolidBuilder& solid, int throttles) {
    solid.set_frame(glm::dmat4(1.0));
    // A raised housing with a slot for each arm, a scale beside it, and screws at its corners.
    solid.box({-0.478, 0.470, -3.125}, {-0.368, 0.4865, -2.835}, kDarkGray);
    const auto slots = throttles == 2 ? std::vector{-0.434, -0.388} : std::vector{-0.455};
    for (const double x : slots) {
        solid.box({x - 0.0085, 0.4862, -3.108}, {x + 0.0085, 0.4869, -2.852}, kBlack);
        for (const double side : {-1.0, 1.0}) { // Brushes that keep dust and light out.
            solid.box({x + side * 0.0062 - 0.0022, 0.4866, -3.106},
                      {x + side * 0.0062 + 0.0022, 0.4884, -2.854}, kRubber);
        }
    }
    const double middle = throttles == 2 ? -0.411 : -0.425;
    const glm::dmat4 top = glm::translate(glm::dmat4(1.0), glm::dvec3(middle, 0.4868, 0.0)) *
                           glm::rotate(glm::dmat4(1.0), glm::radians(-90.0), glm::dvec3(1.0, 0.0, 0.0));
    solid.set_frame(top);
    for (const auto& [z, word] : {std::pair{-3.075, "MAX"}, std::pair{-3.010, "MIL"},
                                  std::pair{-2.915, "IDLE"}, std::pair{-2.870, "OFF"}}) {
        solid.text({0.0, -z}, 0.0, 0.0036, word, kLettering);
        for (const double x : {-0.0115, 0.0115}) {
            solid.line({x - 0.002, -z}, {x + 0.002, -z}, 0.0, 0.0006, kLettering);
        }
    }
    for (const double x : {-0.474 - middle, -0.372 - middle}) {
        for (const double z : {-3.117, -2.843}) {
            solid.cylinder({x, -z}, 0.0, 0.0009, 0.0036, 0.0030, kDarkMetal, 12);
        }
    }
}

void add_gear_guide(SolidBuilder& solid) {
    solid.set_frame(body_from_surface(Surface::kLeftAux));
    solid.box({(kGearHandleMm - glm::dvec2(5.0, 33.0)) * 0.001, 0.002},
              {(kGearHandleMm + glm::dvec2(5.0, 33.0)) * 0.001, 0.0032}, kBlack);
    for (const glm::dvec2& light : kGearLightsMm) {
        solid.cylinder(light * 0.001, 0.0, 0.004, 0.0065, 0.006, kBlack);
    }
}

namespace {

constexpr glm::dvec3 kColumnFootM{0.0, 0.265, -3.31};
constexpr glm::dvec3 kCenterGripM{0.0, 0.560, -3.245};

} // namespace

core::MeshData center_stick() {
    // Upright, and turned a little for the right hand.
    const glm::dmat4 place = glm::translate(glm::dmat4(1.0), kCenterGripM) *
                             glm::rotate(glm::dmat4(1.0), glm::radians(12.0), glm::dvec3(0.0, 1.0, 0.0)) *
                             glm::translate(glm::dmat4(1.0), glm::dvec3(-0.2965, -0.545, 3.205));
    SolidBuilder solid;
    solid.rod({kColumnFootM, kCenterGripM - glm::dvec3(0.0, 0.10, 0.03),
               kCenterGripM + glm::dvec3(0.0, 0.012, 0.0)},
              0.0165, Paint{0.10, 0.105, 0.11, 0.0, Finish::kMetal}, 18);
    solid.rod({kCenterGripM - glm::dvec3(0.0, 0.062, 0.012), kCenterGripM - glm::dvec3(0.0, 0.040, 0.008)},
              0.0230, kMetal, 20);
    core::MeshData stick = solid.take();
    const core::MeshData grip = moved(cockpit_part(CockpitPart::kStick), place);
    const auto first = static_cast<std::uint32_t>(stick.positions.size());
    stick.positions.insert(stick.positions.end(), grip.positions.begin(), grip.positions.end());
    stick.normals.insert(stick.normals.end(), grip.normals.begin(), grip.normals.end());
    stick.uvs.insert(stick.uvs.end(), grip.uvs.begin(), grip.uvs.end());
    stick.colors.insert(stick.colors.end(), grip.colors.begin(), grip.colors.end());
    stick.indices.reserve(stick.indices.size() + grip.indices.size());
    for (const std::uint32_t index : grip.indices) {
        stick.indices.push_back(first + index);
    }
    return stick;
}

PartPose center_stick_pose(const CockpitReadings& readings) {
    const auto about = [](double angle_rad, const glm::dvec3& axis) {
        return glm::rotate(glm::translate(glm::dmat4(1.0), kColumnFootM), angle_rad, axis) *
               glm::translate(glm::dmat4(1.0), -kColumnFootM);
    };
    PartPose stick;
    stick.motion = about(readings.hands.pitch * glm::radians(10.0), {1.0, 0.0, 0.0}) *
                   about(-readings.hands.roll * glm::radians(12.0), {0.0, 0.0, 1.0});
    return stick;
}

core::MeshData glass_part(CockpitPart part) {
    SolidBuilder solid;
    switch (part) {
    case CockpitPart::kThrottle:
        solid.set_frame(glm::translate(glm::dmat4(1.0), glm::dvec3(-0.411, 0.486, -2.99)));
        add_twin_throttles(solid, 0.046);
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

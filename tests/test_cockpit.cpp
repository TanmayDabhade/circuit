#include "game/cockpit_design.h"
#include "game/cockpit_displays.h"
#include "game/cockpit_grips.h"
#include "game/cockpit_layout.h"
#include "game/cockpit_light.h"
#include "game/cockpit_mesh.h"
#include "game/cockpit_readings.h"
#include "game/flight_cameras.h"
#include "game/pilot_head.h"
#include "game/solid_builder.h"

#include <algorithm>
#include <array>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vector_relational.hpp>
#include <iterator>
#include <string>
#include <vector>

namespace {

using namespace circuit;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using game::CockpitPart;
using game::Finish;
using game::Kind;
using game::SkyLight;
using game::SolidBuilder;
using game::Surface;
using input::Key;

glm::dvec3 moved(CockpitPart part, const game::CockpitReadings& readings, const glm::dvec3& point) {
    return {game::cockpit_part_pose(part, readings, 0.0).motion * glm::dvec4(point, 1.0)};
}

glm::dvec3 middle_of(CockpitPart part) {
    const core::MeshData mesh = game::cockpit_part(part);
    glm::vec3 low = mesh.positions.front();
    glm::vec3 high = low;
    for (const glm::vec3& point : mesh.positions) {
        low = glm::min(low, point);
        high = glm::max(high, point);
    }
    return (low + high) / 2.0F;
}

glm::dvec3 place_of(const game::CockpitItem& item) {
    return {game::body_from_surface(item.surface) *
            glm::dvec4(item.x_mm / 1000.0, item.y_mm / 1000.0, 0.006, 1.0)};
}

void check_mesh(const core::MeshData& mesh) {
    const std::size_t count = mesh.positions.size();
    REQUIRE(count > 0);
    REQUIRE(mesh.normals.size() == count);
    REQUIRE(mesh.uvs.size() == count);
    REQUIRE(mesh.indices.size() % 3 == 0);
    REQUIRE(std::ranges::max(mesh.indices) < count);
    bool inside = true;
    bool unit = true;
    for (std::size_t i = 0; i < count; ++i) {
        const glm::vec3 at = mesh.positions[i];
        // Between the skin of the fuselage: 0.58 m to each side at the consoles, floor at 0.25 m, canopy
        // at 1.48 m, measured from f16c_lod0.glb. Not a number would fail too.
        inside =
            inside && std::abs(at.x) < 0.58F && at.y > 0.2F && at.y < 1.48F && at.z > -4.25F && at.z < -1.25F;
        unit = unit && std::abs(glm::length(mesh.normals[i]) - 1.0F) < 1e-4F;
    }
    CHECK(inside);
    CHECK(unit);
}

} // namespace

TEST_CASE("The panels have the sizes that were measured on the originals", "[cockpit]") {
    struct Panel {
        Surface surface;
        double x_mm;
        double y_mm;
        double width_mm;
        double height_mm;
    };
    // docs/reference/F16C_COCKPIT.md, "published". A point on each panel finds it.
    constexpr std::array<Panel, 9> kPanels = {{
        {Surface::kMain, -172.0, -176.0, 141.0, 141.0},        // Left multifunction display.
        {Surface::kMain, 165.0, -176.0, 141.0, 141.0},         // Right.
        {Surface::kPedestal, -46.5, -101.0, 83.0, 83.0},       // Airspeed.
        {Surface::kPedestal, 41.6, -101.0, 83.0, 83.0},        // Altimeter.
        {Surface::kPedestal, -1.0, -185.0, 83.0, 83.0},        // Attitude.
        {Surface::kLeftConsole, -80.0, -80.0, 146.05, 123.82}, // Radio.
        {Surface::kLeftConsole, -80.0, -310.0, 146.05, 66.67}, // Electronic countermeasures.
        {Surface::kLeftConsole, -190.0, -50.0, 75.6, 66.67},   // Manual pitch.
        {Surface::kRightConsole, 156.0, -35.0, 146.05, 37.3},  // Sensor power.
    }};
    for (const Panel& panel : kPanels) {
        CAPTURE(panel.x_mm, panel.y_mm);
        bool found = false;
        for (const game::CockpitItem& item : game::cockpit_items()) {
            if (item.kind == Kind::kPlate && item.surface == panel.surface &&
                std::abs(item.x_mm - panel.x_mm) < item.width_mm / 2.0 &&
                std::abs(item.y_mm - panel.y_mm) < item.height_mm / 2.0) {
                found = true;
                // The edges were read to 1.5 pixels of the drawing each, 0.55 mm.
                CHECK_THAT(item.width_mm, WithinAbs(panel.width_mm, 1.1));
                CHECK_THAT(item.height_mm, WithinAbs(panel.height_mm, 1.1));
            }
        }
        CHECK(found);
    }
}

TEST_CASE("No two controls are in the same place", "[cockpit]") {
    const auto items = game::cockpit_items();
    for (std::size_t i = 0; i < items.size(); ++i) {
        for (std::size_t j = i + 1; j < items.size(); ++j) {
            if (game::is_movable(items[i].kind) && game::is_movable(items[j].kind) &&
                items[i].surface == items[j].surface) {
                CAPTURE(i, j, items[i].text, items[j].text);
                // The keys of the displays are 9.8 mm wide and the closest neighbours.
                REQUIRE(std::hypot(items[i].x_mm - items[j].x_mm, items[i].y_mm - items[j].y_mm) > 9.5);
            }
        }
    }
}

TEST_CASE("The cockpit is built inside the fuselage", "[cockpit]") {
    check_mesh(game::cockpit_structure());
    check_mesh(game::cockpit_switches(game::f16c_cockpit(), game::untouched(game::f16c_cockpit())));
    check_mesh(game::cockpit_display_faces());
    check_mesh(game::head_up_display_face());
    for (std::size_t i = 0; i < game::kCockpitPartCount; ++i) {
        CAPTURE(i);
        check_mesh(game::cockpit_part(static_cast<CockpitPart>(i)));
    }
}

TEST_CASE("A rounded box closes, faces out and stays in its size", "[cockpit]") {
    SolidBuilder solid;
    const glm::dvec3 low(-0.01, -0.02, -0.03);
    const glm::dvec3 high(0.01, 0.02, 0.03);
    solid.box(low, high, {0.5, 0.5, 0.5, 0.0, Finish::kMetal});
    const core::MeshData mesh = solid.take();
    double volume_m3 = 0.0;
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        const glm::dvec3 a(mesh.positions[mesh.indices[i]]);
        const glm::dvec3 b(mesh.positions[mesh.indices[i + 1]]);
        const glm::dvec3 c(mesh.positions[mesh.indices[i + 2]]);
        volume_m3 += glm::dot(a, glm::cross(b, c)) / 6.0;
    }
    // What the cut edges take away: triangles of round^2 / 2 along 4 times each length, round = 2.5 mm, less
    // than that at the corners. So a positive volume in this range means closed and wound to the outside.
    const double whole_m3 = 0.02 * 0.04 * 0.06;
    const double edges_m3 = 4.0 * (0.02 + 0.04 + 0.06) * 0.0025 * 0.0025 / 2.0;
    CHECK(volume_m3 < whole_m3 - edges_m3 * 0.8);
    CHECK(volume_m3 > whole_m3 - edges_m3);
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        CHECK(glm::all(glm::lessThanEqual(glm::abs(glm::dvec3(mesh.positions[i])), high + 1e-6)));
        CHECK(std::lround(mesh.uvs[i].x) == static_cast<long>(Finish::kMetal));
    }
}

TEST_CASE("A cut surface stays whole and has no long edges", "[cockpit]") {
    SolidBuilder solid;
    solid.face({glm::dvec3(0.0), {0.5, 0.0, 0.0}, {0.5, 0.3, 0.0}, {0.0, 0.3, 0.0}}, {});
    const core::MeshData mesh = game::divided(solid.take(), 0.05F);
    double area_m2 = 0.0;
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        const glm::dvec3 a(mesh.positions[mesh.indices[i]]);
        const glm::dvec3 b(mesh.positions[mesh.indices[i + 1]]);
        const glm::dvec3 c(mesh.positions[mesh.indices[i + 2]]);
        area_m2 += glm::cross(b - a, c - a).z / 2.0;
        CHECK(std::max({glm::distance(a, b), glm::distance(b, c), glm::distance(c, a)}) <= 0.05001);
    }
    CHECK_THAT(area_m2, WithinAbs(0.15, 1e-6)); // Single precision.
}

TEST_CASE("Less of the sky's light arrives in a corner", "[cockpit]") {
    SolidBuilder solid;
    solid.box({-0.5, -0.02, -0.5}, {0.5, 0.0, 0.5}, {});
    solid.box({0.0, 0.0, -0.5}, {0.02, 0.7, 0.5}, {});
    const core::MeshData mesh = solid.take();
    const SkyLight light(std::array<const core::MeshData*, 1>{&mesh});
    const glm::vec3 up(0.0F, 1.0F, 0.0F);
    CHECK(light.at({-0.3F, 0.75F, 0.0F}, up) == 1.0);
    // An endless wall hides half the sky from its foot. This one ends, 48 directions are few: a fifth.
    CHECK_THAT(light.at({-0.02F, 0.0F, 0.0F}, up), WithinAbs(0.5, 0.2));
    CHECK(light.at({-0.02F, 0.0F, 0.0F}, up) < light.at({-0.45F, 0.0F, 0.0F}, up));
}

TEST_CASE("The foot well is darker than the consoles in every aircraft", "[cockpit]") {
    for (const game::CockpitDesign* const design :
         {&game::f16c_cockpit(), &game::f22a_cockpit(), &game::f18c_cockpit(), &game::f35a_cockpit(),
          &game::f15e_cockpit()}) {
        core::MeshData mesh = design->structure();
        SkyLight light(std::array<const core::MeshData*, 1>{&mesh});
        light.shade(mesh);
        double lowest = 1.0;
        for (const glm::vec2& uv : mesh.uvs) {
            REQUIRE(uv.y >= 0.0F);
            REQUIRE(uv.y <= 1.0F);
            lowest = std::min(lowest, static_cast<double>(uv.y));
        }
        CHECK(lowest < 0.5);
        const auto [solid, flat] = game::separated(mesh);
        CHECK(solid.indices.size() + flat.indices.size() == mesh.indices.size());
        CHECK_FALSE(solid.indices.empty());
        CHECK_FALSE(flat.indices.empty());
    }
}

TEST_CASE("The grips have the size of a hand", "[cockpit]") {
    const auto size_of = [](auto build, double from_y_m = -1.0) {
        SolidBuilder solid;
        build(solid);
        glm::dvec3 low(1.0);
        glm::dvec3 high(-1.0);
        for (const glm::vec3& point : solid.take().positions) {
            if (point.y >= from_y_m) {
                low = glm::min(low, glm::dvec3(point));
                high = glm::max(high, glm::dvec3(point));
            }
        }
        return high - low;
    };
    // Estimated from pictures, within a tenth: docs/reference/F16C_COCKPIT.md.
    CHECK_THAT(size_of([](SolidBuilder& s) { game::add_stick_grip(s); }).y, WithinRel(0.19, 0.1));
    CHECK_THAT(size_of([](SolidBuilder& s) { game::add_single_throttle(s); }, 0.06).x, WithinRel(0.175, 0.1));
    CHECK_THAT(size_of([](SolidBuilder& s) { game::add_twin_throttles(s, 0.046); }).y, WithinRel(0.125, 0.1));
    // Those of the F-35, against the switches around them: docs/reference/F35A.md.
    CHECK_THAT(size_of([](SolidBuilder& s) { game::add_square_stick_grip(s); }).y, WithinRel(0.19, 0.1));
    CHECK_THAT(size_of([](SolidBuilder& s) { game::add_sliding_throttle(s); }, 0.02).z, WithinRel(0.13, 0.1));
    // That of the F-22, against the switches around it: docs/reference/F22A.md.
    CHECK_THAT(size_of([](SolidBuilder& s) { game::add_slab_throttles(s, 0.046); }, 0.02).z,
               WithinRel(0.108, 0.1));
    // Of the F/A-18C: as long as four fingers are wide, docs/reference/F18C.md.
    CHECK_THAT(size_of([](SolidBuilder& s) { game::add_barrel_throttles(s, 0.052); }, 0.03).x,
               WithinRel(0.108, 0.1));
}

TEST_CASE("The throttle touches nothing on its way, with room for the hand beside it", "[cockpit]") {
    struct Triangle {
        std::array<glm::dvec3, 3> corners;
        glm::dvec3 low;
        glm::dvec3 high;
    };
    const auto triangles = [](const core::MeshData& mesh) {
        std::vector<Triangle> all;
        for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
            const glm::dvec3 a(mesh.positions[mesh.indices[i]]);
            const glm::dvec3 b(mesh.positions[mesh.indices[i + 1]]);
            const glm::dvec3 c(mesh.positions[mesh.indices[i + 2]]);
            all.push_back({{a, b, c}, glm::min(a, glm::min(b, c)), glm::max(a, glm::max(b, c))});
        }
        return all;
    };
    // Whether an edge of one goes through the other.
    const auto pierces = [](const Triangle& one, const Triangle& other) {
        const auto& [a, b, c] = other.corners;
        const glm::dvec3 normal = glm::cross(b - a, c - a);
        for (std::size_t i = 0; i < 3; ++i) {
            const glm::dvec3 from = one.corners.at(i);
            const glm::dvec3 to = one.corners.at((i + 1) % 3);
            const double before = glm::dot(from - a, normal);
            const double after = glm::dot(to - a, normal);
            if (before * after >= 0.0) {
                continue;
            }
            const glm::dvec3 at = glm::mix(from, to, before / (before - after));
            if (glm::dot(glm::cross(b - a, at - a), normal) >= 0.0 &&
                glm::dot(glm::cross(c - b, at - b), normal) >= 0.0 &&
                glm::dot(glm::cross(a - c, at - c), normal) >= 0.0) {
                return true;
            }
        }
        return false;
    };
    for (const game::CockpitDesign* const design :
         {&game::f16c_cockpit(), &game::f22a_cockpit(), &game::f18c_cockpit(), &game::f35a_cockpit(),
          &game::f15e_cockpit()}) {
        const std::vector<Triangle> throttle = triangles(design->part(CockpitPart::kThrottle));
        glm::dvec3 low(1e9);
        glm::dvec3 high(-1e9);
        for (const Triangle& triangle : throttle) {
            low = glm::min(low, triangle.low);
            high = glm::max(high, triangle.high);
        }
        const double grip_from_y = low.y + 0.055; // Nobody holds the arm under it.
        low.y += 0.012;                           // The foot below this stands in the slot of its rail.
        // Sorted into cells of a centimetre, because there are ten thousand.
        const auto cell_of = [&](const glm::dvec3& point) {
            return glm::ivec3(glm::floor((point - low) / 0.01));
        };
        const glm::ivec3 cells = cell_of(high) + 1;
        std::vector<std::vector<const Triangle*>> grid(static_cast<std::size_t>(cells.x * cells.y * cells.z));
        const auto in_cells = [&](const glm::dvec3& from, const glm::dvec3& to, auto visit) {
            const glm::ivec3 first = glm::max(cell_of(from), glm::ivec3(0));
            const glm::ivec3 last = glm::min(cell_of(to), cells - 1);
            for (int x = first.x; x <= last.x; ++x) {
                for (int y = first.y; y <= last.y; ++y) {
                    for (int z = first.z; z <= last.z; ++z) {
                        visit(grid[static_cast<std::size_t>((x * cells.y + y) * cells.z + z)]);
                    }
                }
            }
        };
        for (const Triangle& triangle : throttle) {
            if (triangle.low.y >= low.y) {
                in_cells(triangle.low, triangle.high, [&](auto& cell) { cell.push_back(&triangle); });
            }
        }
        std::vector<Triangle> around = triangles(design->structure());
        std::ranges::copy(triangles(game::cockpit_switches(*design, game::untouched(*design))),
                          std::back_inserter(around));
        std::erase_if(around, [&](const Triangle& wall) {
            constexpr double kTravelM = 0.1; // To each side of the middle, and a little more.
            return glm::any(glm::lessThan(wall.high, low - kTravelM)) ||
                   glm::any(glm::greaterThan(wall.low, high + kTravelM));
        });
        int hits = 0;
        glm::dvec3 worst(0.0);
        for (const double setting : {0.0, 0.25, 0.5, 0.75, 1.0}) {
            game::CockpitReadings readings;
            readings.hands.throttle = setting;
            const glm::dvec3 shift(design->part_pose(CockpitPart::kThrottle, readings, 0.0).motion[3]);
            // As it is, and a centimetre farther out: a gloved finger between the grip and the wall.
            for (const double out_m : {0.0, 0.010}) {
                const glm::dvec3 by = glm::dvec3(out_m, 0.0, 0.0) - shift;
                for (const Triangle& wall : around) {
                    const Triangle there{{wall.corners[0] + by, wall.corners[1] + by, wall.corners[2] + by},
                                         wall.low + by,
                                         wall.high + by};
                    in_cells(there.low, there.high, [&](const auto& cell) {
                        for (const Triangle* const grip : cell) {
                            if (out_m > 0.0 && grip->low.y < grip_from_y) {
                                continue;
                            }
                            if (pierces(*grip, there) || pierces(there, *grip)) {
                                ++hits;
                                worst = wall.low;
                            }
                        }
                    });
                }
            }
        }
        INFO("Eye " << design->eye_body_m.z << ", near " << worst.x << ", " << worst.y << ", " << worst.z);
        CHECK(hits == 0);
    }
}

TEST_CASE("Stick, throttle, pedals and gear handle move the way the hand does", "[cockpit]") {
    const game::CockpitReadings rest;
    game::CockpitReadings r;
    const glm::dvec3 grip = middle_of(CockpitPart::kStick);
    r.hands.pitch = 1.0; // Pulled.
    CHECK(moved(CockpitPart::kStick, r, grip).z > grip.z + 0.005);
    r.hands = {};
    r.hands.roll = 1.0; // To the right.
    CHECK(moved(CockpitPart::kStick, r, grip).x > grip.x + 0.005);
    CHECK(glm::length(moved(CockpitPart::kStick, rest, grip) - grip) < 1e-12);

    r.hands = {};
    const double idle = moved(CockpitPart::kThrottle, r, {}).z;
    r.hands.throttle = 1.0;
    CHECK(moved(CockpitPart::kThrottle, r, {}).z < idle - 0.1); // Forward.

    r.hands = {};
    const glm::dvec3 left = middle_of(CockpitPart::kPedalLeft);
    const glm::dvec3 right = middle_of(CockpitPart::kPedalRight);
    r.hands.yaw = 1.0; // The right foot pushes.
    CHECK(moved(CockpitPart::kPedalRight, r, right).z < right.z - 0.01);
    CHECK(moved(CockpitPart::kPedalLeft, r, left).z > left.z + 0.01);
    r.hands = {};
    r.hands.brake_left = 1.0; // The toes push the upper half of one pedal.
    CHECK(moved(CockpitPart::kPedalLeft, r, left).z < left.z - 0.005);
    CHECK(glm::length(moved(CockpitPart::kPedalRight, r, right) - right) < 1e-12);

    r.hands = {};
    r.hands.gear_handle = 1.0;
    const glm::dvec3 handle = middle_of(CockpitPart::kGearHandleLight);
    const double down = moved(CockpitPart::kGearHandle, r, handle).y;
    r.hands.gear_handle = 0.0;
    CHECK(moved(CockpitPart::kGearHandle, r, handle).y > down + 0.04);
}

TEST_CASE("The gear lights say what the gear does", "[cockpit]") {
    const auto lit = [](CockpitPart part, double extension) {
        game::CockpitReadings r;
        r.gear_extension = extension;
        return game::cockpit_part_pose(part, r, 0.0).visible;
    };
    CHECK(lit(CockpitPart::kGearLights, 1.0));
    CHECK_FALSE(lit(CockpitPart::kGearLights, 0.99));
    CHECK_FALSE(lit(CockpitPart::kGearHandleLight, 1.0));
    CHECK(lit(CockpitPart::kGearHandleLight, 0.5));
    CHECK_FALSE(lit(CockpitPart::kGearHandleLight, 0.0));
}

TEST_CASE("Hands take time and arrive", "[cockpit]") {
    simulation::AircraftControls controls;
    controls.pitch = 1.0;
    controls.gear_down = false;
    game::HandPositions hands;
    hands.follow(controls, 0.05);
    CHECK_THAT(hands.pitch, WithinAbs(0.25, 1e-12));
    CHECK(hands.gear_handle > 0.0);
    hands.follow(controls, 1.0);
    CHECK(hands.pitch == 1.0);
    CHECK(hands.gear_handle == 0.0);
}

TEST_CASE("Needles stand where the scales of the drawing have the numbers", "[cockpit]") {
    CHECK_THAT(game::needle_angle_deg(CockpitPart::kAltimeterNeedle, 500.0), WithinAbs(180.0, 1e-9));
    CHECK_THAT(game::needle_angle_deg(CockpitPart::kAirspeedNeedle, 150.0), WithinAbs(90.0, 1e-9));
    CHECK_THAT(game::needle_angle_deg(CockpitPart::kRpmNeedle, 80.0), WithinAbs(180.0, 1e-9));
    CHECK_THAT(game::needle_angle_deg(CockpitPart::kRpmNeedle, 85.0), WithinAbs(201.5, 1e-9)); // Between.
    CHECK_THAT(game::needle_angle_deg(CockpitPart::kRpmNeedle, 500.0),
               WithinAbs(322.0, 1e-9)); // At the stop.
    // The needle itself, at rest upwards, turns clockwise for the pilot: 3 o'clock at 150 kt.
    game::CockpitReadings r;
    r.airspeed_kt = 150.0;
    const core::MeshData mesh = game::cockpit_part(CockpitPart::kAirspeedNeedle);
    const glm::dvec3 tip = *std::ranges::max_element(mesh.positions, {}, &glm::vec3::y);
    const glm::dvec3 turned = moved(CockpitPart::kAirspeedNeedle, r, tip);
    CHECK(turned.x > tip.x + 0.02);
    CHECK(turned.y < tip.y - 0.02);
}

TEST_CASE("The attitude ball stays level while the aircraft turns around it", "[cockpit]") {
    // A direction in the world, seen from the aircraft, moves on the ball as it does outside.
    const glm::dmat4 panel = game::body_from_surface(Surface::kPedestal);
    const auto in_panel = [&](const game::CockpitReadings& r, const glm::dvec3& direction) {
        const glm::dmat4 motion = game::cockpit_part_pose(CockpitPart::kAttitudeBall, r, 0.0).motion;
        return glm::dvec3(glm::inverse(panel) * motion * panel * glm::dvec4(direction, 0.0));
    };
    game::CockpitReadings r;
    r.pitch_rad = glm::radians(20.0);
    // The front of the horizon line goes down when the nose goes up.
    CHECK_THAT(in_panel(r, {0.0, 0.0, 1.0}).y, WithinAbs(-std::sin(glm::radians(20.0)), 1e-9));
    r.pitch_rad = 0.0;
    r.bank_rad = glm::radians(30.0);
    // Right wing down: the right end of the horizon goes up.
    CHECK_THAT(in_panel(r, {1.0, 0.0, 0.0}).y, WithinAbs(0.5, 1e-9));
}

TEST_CASE("The compass card has the heading on top", "[cockpit]") {
    game::CockpitReadings r;
    r.heading_rad = glm::radians(90.0);
    const glm::dmat4 panel = game::body_from_surface(Surface::kPedestal);
    const glm::dmat4 motion = game::cockpit_part_pose(CockpitPart::kCompassCard, r, 0.0).motion;
    // East is on the right of a card that shows north.
    const glm::dvec3 east(glm::inverse(panel) * motion * panel * glm::dvec4(1.0, 0.0, 0.0, 0.0));
    CHECK_THAT(east.y, WithinAbs(1.0, 1e-9));
}

TEST_CASE("A switch moves when it is clicked", "[cockpit]") {
    game::CockpitItem toggle{Surface::kMain, Kind::kToggle, 0.0, 0.0, 13.0, 1.0, 0.0, 0, ""};
    CHECK(game::toggle_position(toggle, 0) == 1);
    CHECK(game::toggle_position(toggle, 1) == -1);
    CHECK(game::toggle_position(toggle, 2) == 1);
    toggle.height_mm = 0.0; // From the middle.
    CHECK(game::toggle_position(toggle, 0) == 0);
    CHECK(game::toggle_position(toggle, 1) == 1);

    const auto items = game::cockpit_items();
    const game::SwitchPositions before = game::untouched(game::f16c_cockpit());
    const core::MeshData old_mesh = game::cockpit_switches(game::f16c_cockpit(), before);
    for (const Kind kind : {Kind::kToggle, Kind::kKnob, Kind::kThumbwheel, Kind::kLegendKey, Kind::kButton}) {
        const auto item = std::ranges::find(items, kind, &game::CockpitItem::kind);
        REQUIRE(item != items.end());
        game::SwitchPositions after = before;
        const auto index = static_cast<std::size_t>(item - items.begin());
        ++after.clicks.at(index);
        after.held = index;
        CHECK(game::cockpit_switches(game::f16c_cockpit(), after).positions != old_mesh.positions);
    }
}

TEST_CASE("A red cover stays open and a rocker springs back", "[cockpit]") {
    const game::CockpitDesign& design = game::cockpit_design("f35a");
    const game::SwitchPositions before = game::untouched(design);
    const auto old_mesh = game::cockpit_switches(design, before).positions;
    const auto clicked = [&](Kind kind, bool held) {
        const auto item = std::ranges::find(design.items, kind, &game::CockpitItem::kind);
        REQUIRE(item != design.items.end());
        game::SwitchPositions after = before;
        const auto index = static_cast<std::size_t>(item - design.items.begin());
        ++after.clicks.at(index);
        if (held) {
            after.held = index;
        }
        return game::cockpit_switches(design, after).positions;
    };
    CHECK(clicked(Kind::kGuarded, false) != old_mesh);
    CHECK(clicked(Kind::kRocker, true) != old_mesh);
    CHECK(clicked(Kind::kRocker, false) == old_mesh);
}

TEST_CASE("The pilot can see and reach every control", "[cockpit]") {
    // Head positions a player can take: upright, leaning to either side, and down and forward.
    std::vector<glm::dvec3> eyes;
    for (const double x : {0.0, game::PilotHead::kLowestLeanM.x, game::PilotHead::kHighestLeanM.x}) {
        for (const double y : {0.0, -0.15, game::PilotHead::kLowestLeanM.y}) {
            for (const double z : {0.0, -0.15, game::PilotHead::kLowestLeanM.z}) {
                eyes.push_back(game::kPilotEyeBodyM + glm::dvec3(x, y, z));
            }
        }
    }
    const auto items = game::cockpit_items();
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (!game::is_movable(items[i].kind)) {
            continue;
        }
        const glm::dvec3 place = place_of(items[i]);
        const bool reached = std::ranges::any_of(eyes, [&](const glm::dvec3& eye) {
            const auto target =
                game::cockpit_target(game::f16c_cockpit(), eye, glm::normalize(place - eye), 1.0);
            return target && !target->gear_handle && target->item == i;
        });
        CAPTURE(i, items[i].x_mm, items[i].y_mm);
        CHECK(reached);
    }
    const glm::dvec3 up(0.0, 1.0, 0.0);
    CHECK_FALSE(game::cockpit_target(game::f16c_cockpit(), game::kPilotEyeBodyM, up, 1.0));
    game::CockpitReadings r;
    for (const double handle : {0.0, 1.0}) {
        r.hands.gear_handle = handle;
        const glm::dvec3 wheel = moved(CockpitPart::kGearHandle, r, middle_of(CockpitPart::kGearHandleLight));
        const auto target = game::cockpit_target(game::f16c_cockpit(), game::kPilotEyeBodyM,
                                                 glm::normalize(wheel - game::kPilotEyeBodyM), handle);
        CHECK((target && target->gear_handle));
    }
}

TEST_CASE("The head turns with the mouse, leans with the keys and comes back", "[cockpit]") {
    game::PilotHead head;
    const glm::dvec3 rest = head.eye_body_m();
    const auto ahead = [&] { return -glm::dvec3(head.body_from_eye()[2]); };

    input::InputState drag;
    drag.set_orbit_button(true);
    drag.add_mouse_motion({100.0F, 0.0F});
    const double before = ahead().x;
    head.update(drag, 0.016);
    CHECK(ahead().x > before + 0.1); // To the right.
    for (int i = 0; i < 100; ++i) {
        head.update(drag, 0.016);
    }
    CHECK(ahead().z > 0.9); // Over the shoulder, and no further round.
    CHECK(ahead().x > 0.2);

    input::InputState lean;
    lean.set_key(Key::kD, true);
    lean.set_key(Key::kW, true);
    lean.set_key(Key::kQ, true);
    for (int i = 0; i < 1000; ++i) {
        head.update(lean, 0.016);
    }
    const glm::dvec3 leaned = head.eye_body_m() - rest;
    CHECK_THAT(leaned.x, WithinAbs(game::PilotHead::kHighestLeanM.x, 1e-12));
    CHECK_THAT(leaned.y, WithinAbs(game::PilotHead::kLowestLeanM.y, 1e-12));
    CHECK_THAT(leaned.z, WithinAbs(game::PilotHead::kLowestLeanM.z, 1e-12));

    input::InputState wheel;
    wheel.add_wheel(3.0F);
    head.update(wheel, 0.016);
    CHECK(head.vertical_fov_rad() < game::PilotHead().vertical_fov_rad());

    input::InputState reset;
    reset.set_key(Key::kR, true);
    head.update(reset, 0.016);
    CHECK(head.eye_body_m() == rest);
    CHECK(head.body_from_eye() == game::PilotHead().body_from_eye());
}

TEST_CASE("The pointer picks the direction that the picture shows there", "[cockpit]") {
    const game::PilotHead head;
    const glm::dvec2 window(1600.0, 900.0);
    const glm::dvec3 ahead = -glm::dvec3(head.body_from_eye()[2]);
    CHECK(glm::length(head.direction_body(window / 2.0, window) - ahead) < 1e-12);
    // The upper edge is half the vertical field of view above the middle, by definition.
    const glm::dvec3 top = head.direction_body({800.0, 0.0}, window);
    CHECK_THAT(std::acos(glm::dot(top, ahead)), WithinAbs(head.vertical_fov_rad() / 2.0, 1e-9));
    CHECK(top.y > ahead.y);
    CHECK(head.direction_body({1600.0, 450.0}, window).x > 0.3);
}

TEST_CASE("In the cockpit R moves the head and the view stays there", "[cockpit][camera]") {
    const game::AircraftPose pose;
    game::FlightCameras cameras(pose);
    cameras.select_view("cockpit");
    input::InputState keys;
    keys.set_key(Key::kR, true);
    cameras.update(keys, 0.016, pose);
    REQUIRE(cameras.pilot() != nullptr);
    cameras.select_view("chase");
    CHECK(cameras.pilot() == nullptr);
}

TEST_CASE("The head-up display lies on the world", "[cockpit]") {
    game::CockpitReadings r;
    r.pitch_rad = glm::radians(3.0);
    r.velocity_body_m_s = {0.0, -std::sin(glm::radians(3.0)) * 100.0, -std::cos(glm::radians(3.0)) * 100.0};
    // Level flight with the nose 3 degrees up: the marker is on the horizon, 3 degrees below the nose.
    const glm::dvec3 horizon = glm::normalize(r.velocity_body_m_s);
    for (const glm::dvec3& lean : {glm::dvec3(0.0), glm::dvec3(0.03, -0.02, -0.1)}) {
        const glm::dvec3 eye = game::kPilotEyeBodyM + lean;
        const core::Image image = game::head_up_display(r, eye);
        const glm::dvec2 at = game::on_head_up_display(eye, horizon);
        REQUIRE(at.x > 40.0);
        REQUIRE(at.x < image.width - 40.0);
        REQUIRE(at.y > 40.0);
        REQUIRE(at.y < image.height - 40.0);
        const auto ink = [&](double x, double y) {
            return image
                .rgba[4 * (static_cast<std::size_t>(y) * image.width + static_cast<std::size_t>(x)) + 3];
        };
        CHECK(ink(at.x + 15.0, at.y) > 128); // A wing of the marker.
        CHECK(ink(at.x, at.y) < 128);        // The middle of its ring is open.
        // The ray from the eye through that point of the glass is the direction itself.
        const game::HudGlass glass = game::hud_glass();
        const glm::dvec3 point = glass.center +
                                 glass.right * ((at.x / image.width * 2.0 - 1.0) * glass.half_width_m) -
                                 glass.up * ((at.y / image.height * 2.0 - 1.0) * glass.half_height_m);
        CHECK(glm::length(glm::normalize(point - eye) - horizon) < 1e-9);
    }
    CHECK(game::on_head_up_display(game::kPilotEyeBodyM, {0.0, 0.0, 1.0}).x < -1000.0); // Behind.
}

TEST_CASE("The runway is shown where it is, with the way back to its line and glide path", "[cockpit]") {
    // A runway to the east on the equator, 3 km long. The aircraft flies east, 5 km before the threshold.
    const simulation::GeodeticPosition threshold{};
    const simulation::LocalFrame frame(threshold);
    const auto sight_from = [&](double before_m, double right_m, double up_m) {
        simulation::AircraftState state;
        state.position_ecef_m = frame.position_to_ecef({-before_m, up_m, right_m}); // Right of east is south.
        state.ecef_from_body =
            frame.ecef_from_local() * glm::angleAxis(glm::radians(-90.0), glm::dvec3(0.0, 1.0, 0.0));
        return game::runway_sight(state, threshold, glm::radians(90.0), 3000.0, 45.0);
    };
    const double on_path_m = 5300.0 * std::tan(glm::radians(3.0));
    const auto on = sight_from(5000.0, 0.0, on_path_m);
    CHECK(on.line_received);
    CHECK(on.path_received);
    CHECK_THAT(on.right_of_line_rad, WithinAbs(0.0, 1e-9));
    // The height was measured upright at the threshold; 300 m on, upright has turned by 300 m / R = 0.0027
    // deg.
    CHECK_THAT(glm::degrees(on.above_path_rad), WithinAbs(0.0, 0.003));
    CHECK_THAT(on.distance_m, WithinAbs(std::hypot(5000.0, on_path_m), 0.01));
    CHECK_THAT(glm::degrees(on.bearing_rad), WithinAbs(90.0, 1e-6));
    // Straight ahead and 3 degrees down.
    CHECK_THAT(on.direction_body.x, WithinAbs(0.0, 1e-9));
    CHECK_THAT(glm::degrees(std::asin(on.direction_body.y)), WithinAbs(-3.0, 1e-6));

    const auto off = sight_from(5000.0, 100.0, on_path_m + 60.0);
    CHECK_THAT(off.right_of_line_rad, WithinAbs(std::atan2(100.0, 8000.0), 1e-6));
    CHECK(off.above_path_rad > 0.0);
    CHECK_FALSE(sight_from(-500.0, 0.0, 50.0).line_received);         // Past the threshold.
    CHECK_FALSE(sight_from(5000.0, 7000.0, on_path_m).line_received); // Far to the side.
    CHECK_FALSE(sight_from(30'000.0, 0.0, 1000.0).path_received);     // Out of reach.

    // The diamond lies on the runway, and the bars lead back: left and down for one right of and above the
    // path.
    game::CockpitReadings r;
    r.heading_rad = glm::radians(90.0);
    r.velocity_body_m_s = {0.0, -80.0 * std::sin(glm::radians(3.0)), -80.0 * std::cos(glm::radians(3.0))};
    const auto ink = [&](const core::Image& image, const glm::dvec2& at) {
        return image
            .rgba[4 * (static_cast<std::size_t>(at.y) * image.width + static_cast<std::size_t>(at.x)) + 3];
    };
    const glm::dvec2 marker =
        game::on_head_up_display(game::kPilotEyeBodyM, glm::normalize(r.velocity_body_m_s));
    r.runway = off;
    r.runway->right_of_line_rad = r.runway->full_line_rad / 2.0; // Half of 60 pixels.
    r.runway->above_path_rad = r.runway->full_path_rad / 2.0;
    const core::Image image = game::head_up_display(r, game::kPilotEyeBodyM);
    CHECK(ink(image, marker + glm::dvec2(-30.0, 40.0)) > 128);
    CHECK(ink(image, marker + glm::dvec2(40.0, 30.0)) > 128);
    CHECK(ink(image, marker + glm::dvec2(30.0, -40.0)) < 128);
    r.on_ground = true; // Nothing of it on the ground.
    CHECK(ink(game::head_up_display(r, game::kPilotEyeBodyM), marker + glm::dvec2(-30.0, 40.0)) < 128);
}

TEST_CASE("The instruments read the simulation in cockpit units", "[cockpit]") {
    simulation::AircraftState state;
    state.position_ecef_m = {6'378'137.0, 0.0, 0.0}; // On the equator at sea level.
    state.velocity_ecef_m_s = {0.0, 100.0, 0.0};     // East.
    state.fuel_kg = 1000.0;
    const auto r = game::cockpit_readings({}, state, {});
    CHECK_THAT(r.airspeed_kt, WithinAbs(194.384, 0.001)); // 100 m/s, and at sea level EAS is the true speed.
    CHECK_THAT(r.mach, WithinAbs(100.0 / 340.294, 1e-4));
    CHECK_THAT(r.fuel_lb, WithinAbs(2204.62, 0.01));
    CHECK_THAT(r.cabin_altitude_ft, WithinAbs(0.0, 1e-3));
    state.position_ecef_m.x += 15'000.0 * 0.3048;
    CHECK_THAT(game::cockpit_readings({}, state, {}).cabin_altitude_ft, WithinAbs(8000.0, 1e-3));
}

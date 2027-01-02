// These draw real frames off screen, so they need a GPU.
#include "aircraft/aircraft_definition.h"
#include "aircraft/model_pose.h"
#include "aircraft/stores.h"
#include "engine/core/resource_store.h"
#include "engine/rendering/renderer.h"
#include "game/airfield_scene.h"
#include "game/detail_level.h"
#include "game/effects_layer.h"
#include "game/landscape.h"
#include "game/orbit_camera.h"
#include "game/render_anchor.h"
#include "game/store_meshes.h"
#include "halden.h"
#include "world/approach_guidance.h"
#include "world/carrier.h"
#include "world/carrier_mesh.h"
#include "world/field_frame.h"
#include "world/moon_position.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <string>
#include <utility>
#include <vector>

using namespace circuit;
using Catch::Matchers::ContainsSubstring;

namespace {

constexpr glm::uvec2 kSize{320, 180};

core::ResourceStore resources() {
    return core::ResourceStore::open(CIRCUIT_RESOURCE_DIR).value();
}

rendering::Renderer make_renderer(rendering::GraphicsQuality quality = rendering::GraphicsQuality::kLow) {
    return rendering::Renderer::create({nullptr, kSize}, quality).value();
}

glm::vec3 mean_color(const core::Image& image, glm::uvec2 from, glm::uvec2 to) {
    glm::vec3 sum(0.0F);
    for (unsigned y = from.y; y < to.y; ++y) {
        for (unsigned x = from.x; x < to.x; ++x) {
            const std::size_t at = 4 * (std::size_t{y} * image.width + x);
            sum += glm::vec3(image.rgba[at], image.rgba[at + 1], image.rgba[at + 2]);
        }
    }
    return sum / static_cast<float>((to.x - from.x) * (to.y - from.y));
}

int differing_pixels(const core::Image& a, const core::Image& b) {
    int count = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) {
        int difference = 0;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            difference += std::abs(int{a.rgba[i + channel]} - int{b.rgba[i + channel]});
        }
        count += difference > 24 ? 1 : 0;
    }
    return count;
}

} // namespace

TEST_CASE("The airfield scene draws sky above ground with the aircraft between", "[rendering]") {
    rendering::Renderer renderer = make_renderer();
    const core::ResourceStore store = resources();
    game::FlightPlan plan{halden()};
    plan.loadout = {}; // Tanks would hide a part of the fuselage and stay when it goes.
    auto scene = game::AirfieldScene::load(renderer, store, plan);
    REQUIRE(scene);
    game::OrbitCamera camera(scene.value().aircraft_pose().position_m);
    camera.select_view("left");
    renderer.set_camera(camera.view());
    const core::Image image = renderer.draw_and_capture().value();
    REQUIRE(image.width == kSize.x);

    const glm::vec3 sky = mean_color(image, {0, 0}, {kSize.x, 20});
    const glm::vec3 ground = mean_color(image, {0, kSize.y - 20}, {kSize.x, kSize.y});
    CHECK(sky.z > sky.x + 10.0F);
    CHECK(sky.z > ground.z + 20.0F);
    CHECK(ground.x > 10.0F);

    // Moving the model out of view must change the picture by most of its outline from the side: without the
    // fin 21.8 m2, measured on the triangles of f16c_lod0.glb, so 1.45 m high on average over its 15 m. Up to
    // a quarter, in the shade of the wing, may have the colour of the ground behind it.
    const double length_px = renderer.model_size_px({0});
    REQUIRE(length_px > 100.0);
    renderer.set_model_transform({0}, glm::dmat4(0.0) + glm::dmat4(1.0) * 1e-6);
    const core::Image empty = renderer.draw_and_capture().value();
    CHECK(differing_pixels(image, empty) > 0.75 * length_px * length_px * 1.45 / 15.0);
}

TEST_CASE("The picture darkens after sunset but does not go black", "[rendering]") {
    auto renderer = make_renderer();
    const auto brightness = [&renderer](float sun_elevation_rad) {
        renderer.set_sun({std::cos(sun_elevation_rad), std::sin(sun_elevation_rad), 0.0F});
        renderer.set_camera({glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, 2.0, 0.0)), 1.0});
        const core::Image image = renderer.draw_and_capture().value();
        return mean_color(image, {0, 0}, {kSize.x, kSize.y / 2}).z;
    };
    const float day = brightness(0.7F);
    const float dusk = brightness(-0.14F); // 8 degrees below the horizon.
    const float night = brightness(-0.6F);
    CHECK(dusk < day);
    CHECK(night < dusk);
    CHECK(night > 0.0F);
    CHECK(brightness(0.7F) == day); // The way back is the same.
}

TEST_CASE("Clouds stand in the sky, shade the ground and go away again", "[rendering]") {
    auto renderer = make_renderer();
    const core::ResourceStore store = resources();
    REQUIRE(game::AirfieldScene::load(renderer, store, {halden()}));
    renderer.set_sun({0.0F, 1.0F, 0.0F});
    const auto picture = [&renderer](double pitch_rad) {
        renderer.set_camera({glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, 300.0, 0.0)),
                                         pitch_rad, glm::dvec3(1.0, 0.0, 0.0)),
                             1.0});
        return renderer.draw_and_capture().value();
    };
    const auto green = [](const core::Image& image) { return mean_color(image, {0, 0}, kSize).y; };
    const core::Image clear_sky = picture(0.7);
    const core::Image sunny = picture(-0.9);
    // Everywhere, so that the place of a single cloud does not matter.
    REQUIRE(renderer.set_clouds({1.0, 1500.0, 2500.0}, store.path("shaders")));
    CHECK(differing_pixels(picture(0.7), clear_sky) > kSize.x * kSize.y / 2);
    CHECK(green(picture(-0.9)) < 0.9F * green(sunny));
    renderer.resize(kSize); // Makes the pictures for the clouds anew.
    CHECK(green(picture(-0.9)) < 0.9F * green(sunny));
    REQUIRE(renderer.set_clouds({}, store.path("shaders")));
    CHECK(differing_pixels(picture(0.7), clear_sky) == 0);
    CHECK(differing_pixels(picture(-0.9), sunny) == 0);
    CHECK_FALSE(renderer.set_clouds({0.5}, store.path("no_such_folder")));
}

TEST_CASE("Distant ground does not glow against the dark side of the sky at dusk", "[rendering]") {
    auto renderer = make_renderer();
    const core::ResourceStore store = resources();
    auto scene = game::AirfieldScene::load(renderer, store, {halden()});
    REQUIRE(scene);
    renderer.set_sun({std::cos(-0.1F), std::sin(-0.1F), 0.0F}); // Set in the east, 6 degrees down.
    // From 50 m up, looking level to the west.
    renderer.set_camera({glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, 50.0, 0.0)) *
                             glm::rotate(glm::dmat4(1.0), glm::radians(90.0), glm::dvec3(0.0, 1.0, 0.0)),
                         1.0});
    const core::Image image = renderer.draw_and_capture().value();
    const unsigned middle = kSize.y / 2;
    const glm::vec3 sky = mean_color(image, {0, middle - 6}, {kSize.x, middle - 3});
    const glm::vec3 ground = mean_color(image, {0, middle + 1}, {kSize.x, middle + 4});
    INFO("sky " << sky.x << ", ground " << ground.x);
    CHECK(sky.x > 5.0F);
    CHECK(ground.x < sky.x);
}

TEST_CASE("Control input moves the drawn control surfaces", "[rendering]") {
    rendering::Renderer renderer = make_renderer();
    const core::ResourceStore store = resources();
    auto scene = game::AirfieldScene::load(renderer, store, {halden()});
    REQUIRE(scene);
    game::OrbitCamera camera(scene.value().aircraft_pose().position_m);
    camera.select_view("rear");
    renderer.set_camera(camera.view());
    const core::Image neutral = renderer.draw_and_capture().value();
    const core::Image repeated = renderer.draw_and_capture().value();
    simulation::AircraftControls controls;
    controls.pitch = 1.0;
    for (int i = 0; i < 60; ++i) {
        scene.value().step(controls);
    }
    scene.value().present(1.0);
    const core::Image deflected = renderer.draw_and_capture().value();
    CHECK(neutral.rgba == repeated.rgba);
    CHECK(differing_pixels(neutral, deflected) > 150);
}

TEST_CASE("Moving the render frame does not change the picture", "[rendering]") {
    rendering::Renderer renderer = make_renderer();
    const core::ResourceStore store = resources();
    const auto terrain = world::TerrainFunction::load(store.path("assets/world"));
    REQUIRE(terrain);
    auto landscape = game::Landscape::load(renderer, store, terrain.value());
    REQUIRE(landscape);
    renderer.set_sun(glm::normalize(glm::vec3(0.6F, 0.8F, 0.5F)));
    // Near the first airport, and about 1,000 km from it.
    for (const double x_km : {438.0, 1440.0}) {
        CAPTURE(x_km);
        const auto place = world::geodetic_from_map({x_km, 414.0}, 400.0);
        const glm::dvec3 camera = simulation::ecef_from_geodetic(place);
        const glm::dquat ecef_from_camera =
            simulation::LocalFrame(place).ecef_from_local() *
            glm::angleAxis(glm::radians(-90.0), glm::dvec3(0.0, 1.0, 0.0)) * // To the east,
            glm::angleAxis(glm::radians(-15.0), glm::dvec3(1.0, 0.0, 0.0));  // a little down.
        const auto picture_from = [&](const simulation::LocalFrame& frame) {
            landscape.value().place(frame);
            REQUIRE(landscape.value().update(camera, game::Landscape::Wait::kForAllTiles));
            renderer.set_camera({glm::translate(glm::dmat4(1.0), frame.position_to_local(camera)) *
                                     glm::mat4_cast(frame.local_from_ecef() * ecef_from_camera),
                                 1.0});
            return renderer.draw_and_capture().value();
        };
        game::RenderAnchor anchor(
            simulation::ecef_from_geodetic(world::geodetic_from_map({x_km - 0.201, 414.0}, 400.0)));
        const core::Image before = picture_from(anchor.frame());
        REQUIRE(anchor.follow(camera));
        const core::Image after = picture_from(anchor.frame());
        int most = 0;
        int changed = 0;
        int beyond = 0;
        for (std::size_t i = 0; i < before.rgba.size(); ++i) {
            const int difference = std::abs(int{before.rgba[i]} - int{after.rgba[i]});
            most = std::max(most, difference);
            changed += difference > 1 ? 1 : 0;
            beyond += difference > 3 ? 1 : 0;
        }
        INFO("largest difference " << most << ", values off by more than 1: " << changed);
        // Positions are rounded differently, by up to 0.1 mm. Among the edges of thousands of crowns that now
        // and then moves one across a sample, of which a pixel has four: a quarter of its range at most. Four
        // pixels may do so; nothing else may differ by more than 3.
        CHECK(beyond <= 4 * 3);
        CHECK(most <= 64);
        CHECK(changed <= static_cast<int>(before.rgba.size() / 1000));
    }
}

TEST_CASE("Changing the level of detail changes less than half a pixel of movement", "[rendering]") {
    rendering::Renderer renderer = make_renderer(rendering::GraphicsQuality::kHigh);
    const core::ResourceStore store = resources();
    renderer.set_sun(glm::normalize(glm::vec3(-0.4F, 0.8F, 0.6F)));
    // docs/engineering/ASSET_PIPELINE.md and docs/reference/ have the lengths.
    const auto [id, length_m] =
        GENERATE(std::pair{std::string("f16c"), 15.06}, std::pair{std::string("f22a"), 18.92},
                 std::pair{std::string("f18c"), 17.07}, std::pair{std::string("f35a"), 15.67},
                 std::pair{std::string("f15e"), 19.43});
    CAPTURE(id);
    std::vector<rendering::ModelId> models;
    for (const auto& file :
         game::detail_files(store.path("assets/aircraft/" + id + "/" + id + "_lod0.glb"))) {
        models.push_back(renderer.load_model(file).value());
    }
    const auto draw = [&](std::size_t shown, const glm::dvec3& moved_m) {
        for (std::size_t i = 0; i < models.size(); ++i) {
            renderer.set_model_visible(models[i], i == shown);
        }
        renderer.set_model_transform(models[shown], glm::translate(glm::dmat4(1.0), moved_m));
        return renderer.draw_and_capture().value();
    };
    const auto total_difference = [](const core::Image& a, const core::Image& b) {
        std::int64_t sum = 0;
        for (std::size_t i = 0; i < a.rgba.size(); ++i) {
            sum += std::abs(int{a.rgba[i]} - int{b.rgba[i]});
        }
        return sum;
    };

    constexpr double kFovRad = 0.2;
    for (const auto& [size_px, coarser] : {std::pair{300.0, std::size_t{1}}, {150.0, std::size_t{2}}}) {
        const double distance_m = length_m / size_px * kSize.y / 2.0 / std::tan(kFovRad / 2.0);
        for (const double azimuth : {0.0, 90.0, 215.0}) {
            CAPTURE(size_px, azimuth);
            const glm::dmat4 turn =
                glm::rotate(glm::dmat4(1.0), glm::radians(azimuth), glm::dvec3(0.0, 1.0, 0.0)) *
                glm::rotate(glm::dmat4(1.0), glm::radians(-10.0), glm::dvec3(1.0, 0.0, 0.0));
            renderer.set_camera({glm::translate(glm::dmat4(1.0), glm::dvec3(0.4, 1.8, 0.0)) * turn *
                                     glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, 0.0, distance_m)),
                                 kFovRad});
            const core::Image finer = draw(coarser - 1, glm::dvec3(0.0));
            CHECK_THAT(
                renderer.model_size_px(models[coarser - 1]),
                Catch::Matchers::WithinRel(size_px, 0.04)); // The middle of the box is up to 1.7 m off.
            const std::int64_t half_a_pixel =
                total_difference(finer, draw(coarser - 1, glm::dvec3(turn[0]) * (0.5 * length_m / size_px)));
            REQUIRE(half_a_pixel > 0);
            CHECK(total_difference(finer, draw(coarser, glm::dvec3(0.0))) < half_a_pixel);
        }
    }
}

TEST_CASE("Overlays cover the picture without changing their colours", "[rendering]") {
    rendering::Renderer renderer = make_renderer();
    const core::ResourceStore store = resources();
    renderer.set_sun({0.0F, 1.0F, 0.0F});
    const core::Image plain = renderer.draw_and_capture().value();
    const auto material = renderer.load_material(store.path("shaders/overlay.filamat"));
    REQUIRE(material);
    CHECK_FALSE(renderer.add_overlay(renderer.load_material(store.path("shaders/paint.filamat")).value()));
    const auto below = renderer.add_overlay(material.value());
    const auto above = renderer.add_overlay(material.value());
    REQUIRE((below && above));

    // Four opaque colours, and beside them a clear and a half-clear white.
    const core::Image colors{3, 2, {255, 0,  0,   255, 10,  200, 30,  255, 255, 255, 255, 0, //
                                    0,   60, 120, 255, 128, 128, 128, 255, 255, 255, 255, 128}};
    renderer.set_overlay(above.value(), colors, {100, 40});
    renderer.set_overlay(below.value(), {1, 1, {1, 2, 3, 255}}, {100, 40}); // Hidden by the red one.
    const core::Image covered = renderer.draw_and_capture().value();
    for (unsigned y = 0; y < kSize.y; ++y) {
        for (unsigned x = 0; x < kSize.x; ++x) {
            const std::size_t at = 4 * (std::size_t{y} * kSize.x + x);
            const bool inside = x >= 100 && x < 103 && y >= 40 && y < 42;
            const std::size_t from = inside ? 4 * (std::size_t{y - 40} * 3 + (x - 100)) : 0;
            const int alpha = inside ? colors.rgba[from + 3] : 0;
            for (std::size_t channel = 0; channel < 3; ++channel) {
                const int expected = (int{plain.rgba[at + channel]} * (255 - alpha) +
                                      int{colors.rgba[from + channel]} * alpha) /
                                     255;
                CAPTURE(x, y, channel);
                REQUIRE(std::abs(int{covered.rgba[at + channel]} - expected) <= 1); // Rounding.
            }
        }
    }
    renderer.hide_overlay(above.value());
    renderer.hide_overlay(below.value());
    CHECK(renderer.draw_and_capture().value().rgba == plain.rgba);
}

TEST_CASE("The PAPI is red from below the glide path and white from above", "[rendering]") {
    rendering::Renderer renderer = make_renderer();
    const core::ResourceStore store = resources();
    const auto terrain = world::TerrainFunction::load(store.path("assets/world"));
    REQUIRE(terrain);
    auto landscape = game::Landscape::load(renderer, store, terrain.value());
    REQUIRE(landscape);
    renderer.set_sun(glm::normalize(glm::vec3(0.6F, -0.5F, 0.5F))); // Night.
    const world::Airfield& airfield = terrain.value().airfields().front();
    const auto threshold = world::geodetic_from_map(
        world::map_from_field(airfield, {0.0, -airfield.length_m / 2.0}), airfield.elevation_m);
    const world::ApproachGuidance guidance(threshold, airfield.heading_rad, airfield.runway_width_m());
    const world::FieldFrame field(world::geodetic_from_map(airfield.centre_km, airfield.elevation_m),
                                  airfield.heading_rad);
    const glm::dvec3 papi =
        field.position_to_local((guidance.lights_ecef_m()[1] + guidance.lights_ecef_m()[2]) / 2.0);

    // Pixels in the middle of the picture that are clearly red, and that are bright in every colour.
    const auto count = [&](double angle_deg) {
        const glm::dvec3 eye_field = papi + glm::dvec3(0.0, std::tan(glm::radians(angle_deg)), 1.0) * 800.0;
        const glm::dvec3 eye = field.position_to_ecef(eye_field);
        const game::RenderAnchor anchor(eye);
        landscape.value().place(anchor.frame());
        REQUIRE(landscape.value().update(eye, game::Landscape::Wait::kForAllTiles));
        const glm::dvec3 from = anchor.frame().position_to_local(eye);
        const glm::dvec3 to = anchor.frame().position_to_local(field.position_to_ecef(papi));
        renderer.set_camera(
            {glm::inverse(glm::lookAt(from, to, glm::dvec3(0.0, 1.0, 0.0))), 0.05}); // Through binoculars.
        const core::Image image = renderer.draw_and_capture().value();
        int red = 0;
        int white = 0;
        for (unsigned y = kSize.y * 4 / 10; y < kSize.y * 6 / 10; ++y) {
            for (unsigned x = kSize.x / 4; x < kSize.x * 3 / 4; ++x) {
                const std::uint8_t* const pixel = &image.rgba[4 * (std::size_t{y} * kSize.x + x)];
                red += pixel[0] > 120 && pixel[2] < pixel[0] / 2 ? 1 : 0;
                white += pixel[0] > 120 && pixel[2] > pixel[0] * 2 / 3 ? 1 : 0;
            }
        }
        return glm::ivec2(red, white);
    };
    const glm::ivec2 low = count(2.0);
    const glm::ivec2 right = count(3.0);
    const glm::ivec2 high = count(4.0);
    INFO("red and white: " << low.x << " " << low.y << ", " << right.x << " " << right.y << ", " << high.x
                           << " " << high.y);
    CHECK((low.x > 0 && low.y == 0));
    CHECK((high.y > 0 && high.x == 0));
    CHECK((right.x > 0 && right.y > 0));
}

TEST_CASE("The ball of the ship's landing light stands as high as the eye is off the slope", "[rendering]") {
    rendering::Renderer renderer = make_renderer();
    renderer.set_sun(glm::normalize(glm::vec3(0.6F, -0.5F, 0.5F))); // Night.
    const auto material = renderer.load_material(resources().path("shaders/light.filamat"));
    REQUIRE(material);
    REQUIRE(renderer.add_ground_mesh(world::carrier_lights(), material.value()));
    const glm::dvec3 lens = world::carrier::lens_position_m();
    const double turn = glm::radians(world::carrier::kDeckAngleDeg);
    const glm::dvec3 back(std::sin(turn), 0.0, std::cos(turn));
    // How far the middle of the amber light is above the middle of the picture, where the green ones are.
    const auto ball = [&](double off_deg) {
        const double angle = glm::radians(world::carrier::kGlideSlopeDeg + off_deg);
        const glm::dvec3 eye = lens + 500.0 * back + glm::dvec3(0.0, 500.0 * std::tan(angle), 0.0);
        renderer.set_camera({glm::inverse(glm::lookAt(eye, lens, glm::dvec3(0.0, 1.0, 0.0))), 0.012});
        const core::Image image = renderer.draw_and_capture().value();
        double sum = 0.0;
        int count = 0;
        for (unsigned y = 0; y < kSize.y; ++y) {
            for (unsigned x = kSize.x / 2 - 12; x < kSize.x / 2 + 12; ++x) {
                const std::uint8_t* const pixel = &image.rgba[4 * (std::size_t{y} * kSize.x + x)];
                if (pixel[0] > 120 && pixel[2] < pixel[0] / 2) {
                    sum += kSize.y / 2.0 - y;
                    ++count;
                }
            }
        }
        CAPTURE(off_deg);
        REQUIRE(count > 0); // Also on the border between two cells.
        return sum / count;
    };
    const double middle = ball(0.0);
    CHECK(std::abs(middle) < 3.0);
    CHECK(ball(-0.6) < middle - 20.0);
    CHECK(ball(0.6) > middle + 20.0);
    CHECK(ball(0.3) > middle + 8.0);
}

TEST_CASE("Nothing of the landing gear shows when it is up", "[rendering]") {
    rendering::Renderer renderer = make_renderer();
    const core::ResourceStore store = resources();
    // Just after sunset: light from the sky and no shadows. Those are fitted to what casts them, so without
    // the gear the shadow of something else moves by a pixel.
    renderer.set_sun(glm::normalize(glm::vec3(-0.4F, -0.03F, 0.6F)));
    for (const std::string file :
         {"f16c/f16c_lod0.glb", "f16c/f16c_lod1.glb", "f16c/f16c_lod2.glb", "f22a/f22a_lod0.glb",
          "f22a/f22a_lod1.glb", "f22a/f22a_lod2.glb", "f18c/f18c_lod0.glb", "f18c/f18c_lod1.glb",
          "f18c/f18c_lod2.glb", "f35a/f35a_lod0.glb", "f35a/f35a_lod1.glb", "f35a/f35a_lod2.glb",
          "f15e/f15e_lod0.glb", "f15e/f15e_lod1.glb", "f15e/f15e_lod2.glb"}) {
        CAPTURE(file);
        const auto definition =
            aircraft::load_aircraft_definition(
                store.path("assets/aircraft/" + file.substr(0, file.find('/')) + "/aircraft.cfg"))
                .value();
        const auto model = renderer.load_model(store.path("assets/aircraft/" + file)).value();
        std::vector<rendering::NodeId> joints; // All of them before the first one moves.
        for (const aircraft::GearPart& part : definition.model.gear) {
            joints.push_back(renderer.find_node(model, part.node).value());
        }
        const auto draw = [&](double extension, const std::string& taken_away) {
            simulation::AircraftState state;
            state.gear_extension = extension;
            for (std::size_t i = 0; i < joints.size(); ++i) {
                const aircraft::GearPart& part = definition.model.gear[i];
                glm::dmat4 turn = aircraft::gear_rotation(part, state);
                if (!taken_away.empty() && part.node.starts_with(taken_away)) {
                    turn = glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, 500.0, 0.0)) * turn;
                }
                renderer.set_node_motion(joints[i], turn);
            }
            return renderer.draw_and_capture().value();
        };
        // From below: a little ahead of the main wheels, and at the nose wheel.
        const auto nose = std::ranges::find(definition.model.gear, "Wheel_Nose", &aircraft::GearPart::node);
        REQUIRE(nose != definition.model.gear.end());
        for (const double z : {0.0, nose->pivot.z - 1.0}) {
            CAPTURE(z);
            renderer.set_camera({glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(0.2, -8.0, z)),
                                             glm::radians(90.0), glm::dvec3(1.0, 0.0, 0.0)),
                                 0.5});
            const core::Image up = draw(0.0, "");
            // Wheels go with their legs. A picture without them is the same, so the doors hide them.
            CHECK(differing_pixels(up, draw(0.0, "Gear")) == 0);
            CHECK(differing_pixels(up, draw(0.0, "Door")) > 300); // They do cover something.
            CHECK(differing_pixels(up, draw(1.0, "")) > 300);
        }
        renderer.set_model_visible(model, false);
    }
}

TEST_CASE("The doors of the weapon bays hide what is inside until they open", "[rendering]") {
    rendering::Renderer renderer = make_renderer();
    const core::ResourceStore store = resources();
    renderer.set_sun(glm::normalize(glm::vec3(-0.4F, 0.5F, 0.6F)));
    // Those with nothing outside.
    const auto [id, load] = GENERATE(table<std::string, std::string>({{"f22a", "air"},
                                                                      {"f22a", "jdam"},
                                                                      {"f22a", "sdb"},
                                                                      {"f35a", "air"},
                                                                      {"f35a", "jdam"},
                                                                      {"f35a", "lgb"},
                                                                      {"f35a", "sdb"}}));
    CAPTURE(id, load);
    const std::string folder = "assets/aircraft/" + id;
    const auto model = aircraft::load_aircraft_definition(store.path(folder + "/aircraft.cfg")).value().model;
    const auto drawn = renderer.load_model(store.path(folder + "/" + id + "_lod0.glb")).value();
    renderer.set_model_transform(drawn, aircraft::body_from_model(model));
    const auto stores = renderer.add_ground_mesh(
        game::store_mesh(aircraft::loadout_from_text(load, aircraft::carriage_of(id)).value()),
        renderer.load_material(store.path("shaders/cockpit.filamat")).value());
    REQUIRE(stores);
    const auto draw = [&](double opened, bool with_stores) {
        for (const aircraft::BayPart& part : model.bays) {
            renderer.set_node_motion(renderer.find_node(drawn, part.node).value(),
                                     aircraft::bay_rotation(part, opened));
        }
        renderer.set_ground_visible(stores.value(), with_stores);
        return renderer.draw_and_capture().value();
    };
    // From below, and from the left and right of that.
    for (const double side : {0.0, 6.0, -6.0}) {
        CAPTURE(side);
        renderer.set_camera(
            {glm::inverse(glm::lookAt(glm::dvec3(side, -9.0, -2.5), glm::dvec3(0.0, 0.0, -2.5),
                                      glm::dvec3(0.0, 0.0, -1.0))),
             0.7});
        CHECK(differing_pixels(draw(0.0, true), draw(0.0, false)) == 0);
        CHECK(differing_pixels(draw(1.0, true), draw(1.0, false)) > 300);
    }
}

TEST_CASE("A picture on a mesh shows the right way up and can change", "[rendering]") {
    auto renderer = make_renderer();
    const core::ResourceStore store = resources();
    const auto material = renderer.load_material(store.path("shaders/display.filamat"));
    REQUIRE(material);
    core::Image picture{2, 2, {}};
    // Red above green.
    for (const std::uint8_t row : {0, 1}) {
        for (int column = 0; column < 2; ++column) {
            picture.rgba.insert(picture.rgba.end(), {static_cast<std::uint8_t>(row == 0 ? 255 : 0),
                                                     static_cast<std::uint8_t>(row == 0 ? 0 : 255), 0, 255});
        }
    }
    renderer.set_picture(material.value(), picture);
    core::MeshData mesh;
    mesh.positions = {{-9.0F, 9.0F, -5.0F}, {9.0F, 9.0F, -5.0F}, {9.0F, -9.0F, -5.0F}, {-9.0F, -9.0F, -5.0F}};
    mesh.normals.assign(4, {0.0F, 0.0F, 1.0F});
    mesh.uvs = {{0.0F, 0.0F}, {1.0F, 0.0F}, {1.0F, 1.0F}, {0.0F, 1.0F}};
    mesh.indices = {0, 3, 2, 0, 2, 1};
    REQUIRE(renderer.add_ground_mesh(mesh, material.value()));
    renderer.set_camera({glm::dmat4(1.0), 1.0});
    const auto half = [&](bool upper) {
        const core::Image image = renderer.draw_and_capture().value();
        return mean_color(image, {0, upper ? 0 : kSize.y - 20}, {kSize.x, upper ? 20 : kSize.y});
    };
    CHECK(half(true).x > half(true).y + 100.0F);
    CHECK(half(false).y > half(false).x + 100.0F);
    std::ranges::fill(picture.rgba, std::uint8_t{255});
    renderer.set_picture(material.value(), picture);
    CHECK(half(true).z > 150.0F);
}

TEST_CASE("Windows of houses shine at night, and leaves do not", "[rendering]") {
    auto renderer = make_renderer();
    const auto material = renderer.load_material(resources().path("shaders/scenery.filamat"));
    REQUIRE(material);
    renderer.set_sun(glm::normalize(glm::vec3(0.0F, -0.5F, 1.0F)));
    renderer.set_camera({glm::dmat4(1.0), 1.0});
    const auto brightness = [&](std::uint8_t alpha) {
        core::MeshData wall; // Without texture coordinates, as scenery is.
        wall.positions = {
            {-9.0F, 9.0F, -5.0F}, {9.0F, 9.0F, -5.0F}, {9.0F, -9.0F, -5.0F}, {-9.0F, -9.0F, -5.0F}};
        wall.normals.assign(4, {0.0F, 0.0F, 1.0F});
        wall.colors.assign(4, {140, 120, 90, alpha});
        wall.indices = {0, 3, 2, 0, 2, 1};
        const auto drawn = renderer.add_ground_mesh(wall, material.value());
        REQUIRE(drawn);
        const float red = mean_color(renderer.draw_and_capture().value(), {0, 0}, kSize).x;
        renderer.remove_ground_mesh(drawn.value());
        return red;
    };
    const float wall = brightness(0);
    CHECK(brightness(128) > wall + 40.0F);
    CHECK(brightness(255) < wall + 5.0F);
}

TEST_CASE("Moon and stars stand in the night sky, and a flame lights the dark ground", "[rendering]") {
    auto renderer = make_renderer();
    const core::ResourceStore store = resources();
    game::FlightPlan plan{halden()};
    plan.local_time = std::chrono::minutes(21 * 60);
    auto scene = game::AirfieldScene::load(renderer, store, plan);
    REQUIRE(scene);
    const auto picture = [&](const glm::dmat4& render_from_camera, double fov_rad = 0.8) {
        renderer.set_camera({render_from_camera, fov_rad});
        return renderer.draw_and_capture().value();
    };
    const simulation::LocalFrame& frame = scene.value().render_frame();
    const glm::dvec3 eye(0.0, 300.0, 0.0);
    // 07:00 UTC on the next day: see kUtcOffset in airfield_scene.cpp.
    const glm::dvec3 moon = frame.vector_to_local(world::ecef_direction_to_moon(
        std::chrono::sys_days(std::chrono::December / 22 / 2026) + std::chrono::hours(7)));
    const auto towards = [&](const glm::dvec3& direction) {
        return glm::inverse(glm::lookAt(eye, eye + direction, glm::dvec3(0.0, 0.0, -1.0)));
    };
    // A view of 2 degrees: the moon, half a degree across, is bright in the middle and the sky beside it
    // dark.
    const core::Image face = picture(towards(moon), glm::radians(2.0));
    const glm::uvec2 middle = kSize / 2U;
    CHECK(mean_color(face, middle - 6U, middle + 6U).y > 120.0F);
    CHECK(mean_color(face, {0, 0}, {20, 20}).y < 60.0F);
    // Away from the moon, pixels much brighter than the sky around them are stars.
    const core::Image sky = picture(towards(glm::normalize(glm::dvec3(-0.6, 1.0, 0.5))));
    const float mean = mean_color(sky, {0, 0}, kSize).y;
    int bright = 0;
    for (std::size_t i = 1; i < sky.rgba.size(); i += 4) {
        bright += static_cast<float>(sky.rgba[i]) > mean + 15.0F ? 1 : 0;
    }
    INFO("mean " << mean << ", bright " << bright);
    CHECK(bright > 10);

    const glm::dmat4 down =
        glm::translate(glm::dmat4(1.0),
                       glm::dvec3(frame.position_to_local(scene.value().displayed_state().position_ecef_m)) +
                           glm::dvec3(0.0, 40.0, 0.0)) *
        glm::rotate(glm::dmat4(1.0), -1.57, glm::dvec3(1.0, 0.0, 0.0));
    const core::Image dark = picture(down);
    // 2 m above the runway, beside the aircraft, and shining south. The view is 34 m high.
    const rendering::FlameLight flame{
        glm::dvec3(down[3]) + glm::dvec3(0.0, -38.0, 8.0), {0.0F, 0.0F, 1.0F}, 1.0F};
    renderer.set_flame_lights({&flame, 1});
    const auto red = [](const core::Image& image) { return mean_color(image, {140, 138}, {180, 158}).x; };
    const float lit = red(picture(down));
    INFO("lit " << lit << ", dark " << red(dark));
    CHECK(lit > red(dark) + 20.0F);
    renderer.set_flame_lights({});
    CHECK(differing_pixels(picture(down), dark) == 0);
}

TEST_CASE("The sun shines through the canopy into the cockpit", "[rendering]") {
    auto renderer = make_renderer(rendering::GraphicsQuality::kHigh);
    const core::ResourceStore store = resources();
    renderer.set_sun({0.0F, 1.0F, 0.0F});
    const auto material = renderer.load_material(store.path("shaders/cockpit.filamat"));
    REQUIRE(material);
    // A grey plate under the canopy, in the axes of the model, seen from under the glass.
    core::MeshData mesh;
    mesh.positions = {{-3.0F, 2.5F, -0.2F}, {-2.6F, 2.5F, -0.2F}, {-2.6F, 2.5F, 0.2F}, {-3.0F, 2.5F, 0.2F}};
    mesh.normals.assign(4, {0.0F, 1.0F, 0.0F});
    mesh.uvs.assign(4, {0.0F, 0.0F});
    mesh.uvs[1] = {1.0F, 0.0F};
    mesh.uvs[2] = {1.0F, 1.0F};
    mesh.uvs[3] = {0.0F, 1.0F};
    mesh.colors.assign(4, {60, 60, 60, 0});
    mesh.indices = {0, 3, 2, 0, 2, 1};
    REQUIRE(renderer.add_ground_mesh(mesh, material.value()));
    const glm::dmat4 above = glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(-2.8, 2.9, 0.0)),
                                         glm::radians(-90.0), glm::dvec3(1.0, 0.0, 0.0));
    renderer.set_camera({above, glm::radians(20.0), 0.02});
    const float open = mean_color(renderer.draw_and_capture().value(), {0, 0}, kSize).y;
    REQUIRE(renderer.load_model(store.path("assets/aircraft/f16c/f16c_lod0.glb")));
    const float under_glass = mean_color(renderer.draw_and_capture().value(), {0, 0}, kSize).y;
    CHECK(under_glass > 0.9F * open); // The glass is above the camera; its shadow would halve this at least.
}

TEST_CASE("The canopy leaves the edge of the picture clean, and can be looked past", "[rendering]") {
    auto renderer = make_renderer(rendering::GraphicsQuality::kBalanced);
    renderer.set_sun(glm::normalize(glm::vec3(0.6F, 0.03F, 0.8F)));
    // The pilot looks up through the glass at an evening sky, which is smooth.
    const glm::dmat4 eye = glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(-2.8, 2.9, 0.0)),
                                       glm::radians(50.0), glm::dvec3(1.0, 0.0, 0.0));
    renderer.set_camera({eye, glm::radians(60.0), 0.02});
    const auto model = renderer.load_model(resources().path("assets/aircraft/f16c/f16c_lod0.glb"));
    REQUIRE(model);
    const auto brightness = [&] { return mean_color(renderer.draw_and_capture().value(), {0, 0}, kSize).y; };
    const core::Image image = renderer.draw_and_capture().value();
    for (std::uint32_t x = 0; x < kSize.x; ++x) {
        CAPTURE(x);
        const float edge = mean_color(image, {x, 0}, {x + 1, 1}).y;
        const float inside = mean_color(image, {x, 6}, {x + 1, 7}).y;
        CHECK(std::abs(edge - inside) < 12.0F); // The refracting glass gave up to 148 of 255.
    }
    const float through_glass = brightness();
    renderer.set_glass_visible(model.value(), false);
    const float past_glass = brightness();
    CHECK(past_glass > 1.02F * through_glass); // Without its tint.
    renderer.set_light_transmission(0.4);
    CHECK(brightness() < 0.85F * past_glass);
    renderer.set_light_transmission(1.0);
    renderer.set_glass_visible(model.value(), true);
    CHECK(std::abs(brightness() - through_glass) < 1.0F); // Of 255: as before.
}

TEST_CASE("A mesh throws a shadow only if asked to", "[rendering]") {
    const auto ground_under_a_plate = [](bool casts_shadow) {
        rendering::Renderer renderer = make_renderer();
        renderer.set_sun({0.0F, 1.0F, 0.0F});
        const auto material = renderer.load_material(resources().path("shaders/cockpit.filamat"));
        REQUIRE(material);
        const auto plate = [](float half, float height) {
            core::MeshData mesh;
            mesh.positions = {
                {-half, height, -half}, {half, height, -half}, {half, height, half}, {-half, height, half}};
            mesh.normals.assign(4, {0.0F, 1.0F, 0.0F});
            mesh.uvs = {{0.0F, 0.0F}, {1.0F, 0.0F}, {1.0F, 1.0F}, {0.0F, 1.0F}};
            mesh.colors.assign(4, {60, 60, 60, 0});
            mesh.indices = {0, 3, 2, 0, 2, 1};
            return mesh;
        };
        REQUIRE(renderer.add_ground_mesh(plate(20.0F, 0.0F), material.value()));
        REQUIRE(renderer.add_ground_mesh(plate(2.0F, 3.0F), material.value(), casts_shadow));
        // From the side, at the ground in its shadow. What is out of the picture casts none:
        // KNOWN_DEFECTS.md, R01.
        renderer.set_camera({glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(0.0, 2.0, 10.0)),
                                         -std::atan2(2.0, 10.0), glm::dvec3(1.0, 0.0, 0.0)),
                             glm::radians(40.0)});
        const glm::uvec2 middle = kSize / 2U;
        return mean_color(renderer.draw_and_capture().value(), middle - 4U, middle + 4U).y;
    };
    CHECK(ground_under_a_plate(true) < 0.7F * ground_under_a_plate(false));
}

TEST_CASE("Flames, mist and smoke can be seen, and go away again", "[rendering]") {
    rendering::Renderer renderer = make_renderer();
    const auto plan = [] {
        rendering::CloudLayer clouds;
        clouds.cover = 0.6F;
        return clouds;
    }();
    renderer.set_sun({0.3F, 0.8F, 0.5F});
    REQUIRE(renderer.set_clouds(plan, resources().path("shaders")));
    auto layer = game::EffectsLayer::load(renderer, resources(), plan);
    REQUIRE(layer);
    const auto jet =
        aircraft::load_aircraft_definition(resources().path("assets/aircraft/f16c/aircraft.cfg"));
    REQUIRE(jet);
    const simulation::LocalFrame frame({0.3, 0.5, 0.0});
    simulation::AircraftState state;
    state.ecef_from_body = frame.ecef_from_local();
    state.throttle = 1.0;
    // Fast enough for the cone, or slower and with the nose high for all the rest.
    const bool fast = GENERATE(true, false);
    const double alpha_rad = fast ? 0.0 : 0.25;
    const double speed_m_s = fast ? 340.0 : 230.0;
    state.velocity_ecef_m_s =
        state.ecef_from_body * (speed_m_s * glm::dvec3(0.0, -std::sin(alpha_rad), -std::cos(alpha_rad)));
    const glm::dvec3 end_ecef_m = frame.position_to_ecef({0.0, 500.0, 0.0});
    const std::vector<game::AirEffects::Jet> jets{
        {0, &state, &jet.value().configuration, &jet.value().model}};
    renderer.set_camera({glm::inverse(glm::lookAt(glm::dvec3(14.0, 508.0, 18.0), glm::dvec3(0.0, 500.0, 2.0),
                                                  glm::dvec3(0.0, 1.0, 0.0))),
                         glm::radians(50.0)});
    const core::Image before = renderer.draw_and_capture().value();
    for (int i = 60; i >= 0; --i) {
        state.position_ecef_m = end_ecef_m - state.velocity_ecef_m_s * (i / 60.0);
        layer.value().update(1.0 / 60.0, jets, std::nullopt, frame, 500.0);
    }
    const core::Image during = renderer.draw_and_capture().value();
    // At this size the jet would be some 60 pixels long, and what it shows about as large.
    CHECK(differing_pixels(before, during) > 500);
    layer.value().update(60.0, {}, std::nullopt, frame, 500.0);
    CHECK(differing_pixels(before, renderer.draw_and_capture().value()) < 20);
}

TEST_CASE("Resizing changes the size of the picture", "[rendering]") {
    rendering::Renderer renderer = make_renderer();
    renderer.set_sun({0.0F, 1.0F, 0.0F});
    CHECK(renderer.draw_and_capture().value().width == kSize.x);
    renderer.resize({160, 100});
    const core::Image image = renderer.draw_and_capture().value();
    CHECK(image.width == 160);
    CHECK(image.height == 100);
    renderer.resize({0, 0}); // Minimized windows report this.
    CHECK(renderer.draw_and_capture());
}

TEST_CASE("Unreadable models and textures are errors, not crashes", "[rendering]") {
    rendering::Renderer renderer = make_renderer();
    const core::ResourceStore store = resources();
    const auto bad = std::filesystem::temp_directory_path() / "circuit_test_bad.bin";
    std::ofstream(bad, std::ios::binary) << "this is not a model, a material or a picture";

    CHECK_FALSE(renderer.load_model(bad));
    CHECK_FALSE(renderer.load_model(bad.parent_path() / "circuit_test_absent.glb"));

    const auto material = store.path("shaders/terrain.filamat");
    const rendering::MaterialTexture broken{"colorMap", bad, true};
    const rendering::MaterialTexture misnamed{"colourMap", store.path("assets/textures/ground_color.jpg"),
                                              true};
    CHECK_THAT(renderer.load_material(material, {&broken, 1}).error().message,
               ContainsSubstring("Could not decode"));
    CHECK_THAT(renderer.load_material(material, {&misnamed, 1}).error().message,
               ContainsSubstring("no parameter"));

    const auto model = renderer.load_model(store.path("assets/aircraft/f16c/f16c_lod0.glb"));
    REQUIRE(model);
    CHECK_THAT(renderer.find_node(model.value(), "Propeller").error().message,
               ContainsSubstring("Propeller"));
    std::filesystem::remove(bad);
}

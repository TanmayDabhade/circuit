#include "engine/input/input_state.h"
#include "game/flight_cameras.h"

#include <catch_amalgamated.hpp>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <random>
#include <string_view>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using input::Key;

namespace {

glm::dvec3 position(const rendering::CameraView& view) {
    return glm::dvec3(view.render_from_camera[3]);
}

glm::dvec3 forward(const rendering::CameraView& view) {
    return -glm::dvec3(view.render_from_camera[2]);
}

glm::dvec3 seen(const rendering::CameraView& view, const glm::dvec3& point) {
    return glm::dvec3(glm::inverse(view.render_from_camera) * glm::dvec4(point, 1.0));
}

/// The camera's axes are unit length, square and right-handed; NaN fails too.
bool is_rigid(const rendering::CameraView& view) {
    const glm::dmat3 axes(view.render_from_camera);
    return std::abs(glm::determinant(axes) - 1.0) < 1e-9 && std::abs(glm::length(axes[0]) - 1.0) < 1e-9 &&
           std::abs(glm::length(axes[1]) - 1.0) < 1e-9 && std::abs(glm::dot(axes[0], axes[1])) < 1e-9 &&
           std::isfinite(glm::length(position(view)));
}

/// Pitch is nose up and bank right wing down, heading 0 is north.
glm::dquat attitude(double heading, double pitch, double bank) {
    return glm::angleAxis(-heading, glm::dvec3(0, 1, 0)) * glm::angleAxis(pitch, glm::dvec3(1, 0, 0)) *
           glm::angleAxis(-bank, glm::dvec3(0, 0, 1));
}

game::AircraftPose level_at(double speed_m_s, double time_s) {
    game::AircraftPose pose;
    pose.position_m = {0.0, 500.0, -speed_m_s * time_s};
    pose.velocity_m_s = {0.0, 0.0, -speed_m_s};
    return pose;
}

} // namespace

TEST_CASE("No flight camera enters the ground or the airframe", "[camera]") {
    std::mt19937_64 random(20261230); // NOLINT: repeatable on purpose.
    std::normal_distribution<double> normal;
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    const auto pose = [&] {
        game::AircraftPose p;
        // From standing on the wheels to 1,000 m, most of them low, where the ground matters.
        p.position_m = {normal(random) * 1000.0, 1.6 + 1000.0 * std::pow(unit(random), 4.0),
                        normal(random) * 1000.0};
        p.render_from_body =
            glm::normalize(glm::dquat(normal(random), normal(random), normal(random), normal(random)));
        p.velocity_m_s = glm::dvec3(normal(random), normal(random), normal(random)) * 150.0 * unit(random);
        return p;
    };
    const auto check = [](const rendering::CameraView& view, const game::AircraftPose& p) {
        REQUIRE(is_rigid(view));
        REQUIRE(position(view).y >= game::kLowestCameraM - 1e-9);
        REQUIRE(glm::length(position(view) - p.position_m) > game::kAirframeRadiusM);
        // The aircraft is in the picture: in front, and inside the field of view.
        const glm::dvec3 origin = seen(view, p.position_m);
        REQUIRE(-origin.z > 0.0);
        REQUIRE(std::abs(origin.y) < -origin.z * std::tan(0.5 * view.vertical_fov_rad));
    };
    game::ChaseCamera chase;
    game::FlyByCamera fly_by;
    chase.reset({});
    fly_by.reset({});
    for (int i = 0; i < 10'000; ++i) {
        CAPTURE(i);
        // Each state jumps to a new place, much harder than flying there.
        const game::AircraftPose p = pose();
        chase.update(p, 0.1 * unit(random));
        check(chase.view(p), p);
        fly_by.update(p);
        check(fly_by.view(p), p);
        const auto cockpit = game::cockpit_view(p);
        REQUIRE(is_rigid(cockpit));
        REQUIRE(position(cockpit).y >= game::kLowestCameraM);
    }
}

TEST_CASE("Cameras survive looking straight up and down", "[camera]") {
    for (const double pitch : {-90.0, 90.0}) {
        for (const double height : {1.6, 10.0, 25.0, 500.0}) {
            CAPTURE(pitch, height);
            game::AircraftPose p;
            p.position_m.y = height;
            p.render_from_body = attitude(0.0, glm::radians(pitch), 0.0);
            p.velocity_m_s = p.render_from_body * glm::dvec3(0.0, 0.0, -200.0);
            game::ChaseCamera chase;
            chase.reset(p);
            CHECK(is_rigid(chase.view(p)));
            CHECK(glm::length(position(chase.view(p)) - p.position_m) > game::kAirframeRadiusM);
            game::FlyByCamera fly_by;
            fly_by.reset(p);
            CHECK(is_rigid(fly_by.view(p)));
        }
    }
}

TEST_CASE("The chase view holds the aircraft still in steady flight at uneven frame times", "[camera]") {
    game::ChaseCamera camera;
    camera.reset(level_at(250.0, 0.0));
    const auto first = camera.view(level_at(250.0, 0.0));
    const glm::dvec3 place = seen(first, level_at(250.0, 0.0).position_m);
    double time = 0.0;
    for (int frame = 0; frame < 600; ++frame) {
        const double elapsed = frame % 7 == 0 ? 0.031 : 0.0155;
        time += elapsed;
        const auto p = level_at(250.0, time);
        camera.update(p, elapsed);
        const auto view = camera.view(p);
        // 1e-9 m is rounding at 2.5 km from the origin; one pixel at 20 m is about 0.02 m.
        REQUIRE(glm::length(seen(view, p.position_m) - place) < 1e-9);
        REQUIRE(glm::length(forward(view) - forward(first)) < 1e-9);
    }
}

TEST_CASE("The chase view does not depend on the frame rate while the aircraft holds an attitude",
          "[camera]") {
    const auto after_one_second = [](int frames) {
        game::ChaseCamera camera;
        camera.reset({});
        game::AircraftPose turned;
        turned.position_m.y = 500.0;
        turned.render_from_body = attitude(1.0, 0.0, 0.0);
        for (int i = 0; i < frames; ++i) {
            camera.update(turned, 1.0 / frames);
        }
        return forward(camera.view(turned));
    };
    CHECK(glm::length(after_one_second(30) - after_one_second(144)) < 1e-9);
}

TEST_CASE("The chase view turns smoothly and never faster than the aircraft", "[camera]") {
    constexpr double kRate = 0.35; // rad/s, a hard turn.
    constexpr double kElapsed = 1.0 / 60.0;
    game::ChaseCamera camera;
    game::AircraftPose p;
    p.position_m.y = 500.0;
    camera.reset(p);
    glm::dvec3 before = forward(camera.view(p));
    double step_before = 0.0;
    for (int frame = 1; frame <= 300; ++frame) {
        CAPTURE(frame);
        p.render_from_body = attitude(kRate * kElapsed * frame, 0.0, 1.2);
        camera.update(p, kElapsed);
        const auto view = camera.view(p);
        const double step = glm::length(forward(view) - before);
        REQUIRE(step >= step_before - 1e-6); // Speeds up to the turn, without swinging back.
        REQUIRE(step <= kRate * kElapsed + 1e-6);
        REQUIRE_THAT(view.render_from_camera[0].y, WithinAbs(0.0, 1e-9)); // The horizon stays level.
        before = forward(view);
        step_before = step;
    }
}

TEST_CASE("The chase view rights itself after half a loop", "[camera]") {
    game::ChaseCamera camera;
    game::AircraftPose p;
    p.position_m.y = 1000.0;
    camera.reset(p);
    glm::dvec3 up_before(camera.view(p).render_from_camera[1]);
    for (int frame = 1; frame <= 600; ++frame) {
        CAPTURE(frame);
        const double pitch = std::min(frame / 240.0, 1.0) * glm::radians(180.0);
        p.render_from_body = attitude(0.0, pitch, 0.0);
        camera.update(p, 1.0 / 60.0);
        const glm::dvec3 up(camera.view(p).render_from_camera[1]);
        REQUIRE(glm::length(up - up_before) <
                0.12); // About 7 degrees in one frame, at the start of the roll.
        up_before = up;
    }
    CHECK(up_before.y > 0.95); // Upright again, although the aircraft is still on its back.
}

TEST_CASE("The cockpit view is the pilot's", "[camera]") {
    game::AircraftPose p;
    p.position_m = {10.0, 500.0, 20.0};
    const auto level = game::cockpit_view(p);
    CHECK(glm::length(position(level) - glm::dvec3(10.0, 501.25, 17.25)) < 1e-9);
    // Ahead, and a little down to the instruments.
    CHECK(std::abs(forward(level).x) < 1e-9);
    CHECK(forward(level).z < -0.99);
    CHECK(forward(level).y < 0.0);
    p.render_from_body =
        attitude(0.0, 0.0, glm::radians(90.0)); // Right wing down: the ground is on the right.
    CHECK(seen(game::cockpit_view(p), {10.0, 0.0, 17.0}).x > 400.0);
}

TEST_CASE("Every view has a far limit in single precision", "[camera]") {
    // The far plane as Filament takes it from its matrices: the fourth row minus the third.
    std::mt19937 random(7);
    std::uniform_real_distribution<double> angle(-3.1, 3.1);
    const rendering::CameraView outside;
    const rendering::CameraView inside = game::cockpit_view(level_at(0.0, 0.0));
    for (const rendering::CameraView& view : {outside, inside}) {
        CAPTURE(view.near_m);
        CHECK(view.far_m() >= 200'000.0); // The horizon from 3 km up: the square root of 2 * 6371 km * 3 km.
        const double depth = view.far_m() - view.near_m;
        const auto scale = static_cast<float>(-(view.far_m() + view.near_m) / depth);
        const auto shift = static_cast<float>(-2.0 * view.far_m() * view.near_m / depth);
        for (int i = 0; i < 1000; ++i) {
            const glm::dmat3 turned =
                glm::mat3_cast(attitude(angle(random), angle(random) / 2.0, angle(random)));
            const glm::vec3 back(turned[2]);
            const glm::vec3 plane = -back - scale * back;
            REQUIRE(glm::length(plane) > 0.0F);
            // Steps of 1.2e-7 in a difference of 4e-7 can turn it by a third of a radian at most.
            REQUIRE(glm::dot(glm::normalize(plane), back) > std::cos(0.33F));
            REQUIRE(std::isfinite(shift / glm::length(plane)));
        }
    }
}

TEST_CASE("The fly-by camera stands still while the aircraft passes, then moves ahead", "[camera]") {
    game::FlyByCamera camera;
    camera.reset(level_at(200.0, 0.0));
    glm::dvec3 place = position(camera.view(level_at(200.0, 0.0)));
    CHECK(place.z < -500.0);
    int moves = 0;
    double nearest = 1e9;
    for (int frame = 1; frame <= 60 * 20; ++frame) {
        const auto p = level_at(200.0, frame / 60.0);
        camera.update(p);
        const glm::dvec3 now = position(camera.view(p));
        nearest = std::min(nearest, glm::length(now - p.position_m));
        if (glm::length(now - place) > 1e-6) { // More than rounding.
            ++moves;
            CHECK(now.z < p.position_m.z - 500.0); // Ahead again.
        }
        place = now;
    }
    // Placed 600 m ahead and left 720 m behind: 6.6 s for each pass.
    CHECK(moves == 3);
    CHECK_THAT(nearest, WithinAbs(25.1, 0.2)); // 25 m beside and 2 m above the path.
}

TEST_CASE("View keys and names choose the camera", "[camera]") {
    for (const std::string_view name : {"chase", "cockpit", "flyby", "quarter", "runway"}) {
        CHECK(game::FlightCameras::has_view(name));
    }
    CHECK_FALSE(game::FlightCameras::has_view("inside"));

    const game::AircraftPose p = level_at(100.0, 0.0);
    game::FlightCameras cameras(p);
    const auto press = [&](Key key) {
        input::InputState input;
        input.set_key(key, true);
        cameras.update(input, 0.0, p);
        return position(cameras.view());
    };
    CHECK(press(Key::k8).z > 15.0);
    CHECK_THAT(press(Key::k9).z, WithinAbs(-2.75, 1e-9));
    CHECK(press(Key::k0).z < -250.0);
    CHECK(press(Key::k2).x < -15.0); // Left of the aircraft.
    cameras.select_view("cockpit");
    CHECK_THAT(position(cameras.view()).z, WithinAbs(-2.75, 1e-9));
}

TEST_CASE("The inspection camera travels with the aircraft", "[camera]") {
    game::FlightCameras cameras(level_at(100.0, 0.0));
    const input::InputState nothing;
    cameras.update(nothing, 0.016, level_at(100.0, 0.0));
    const glm::dvec3 before = seen(cameras.view(), level_at(100.0, 0.0).position_m);
    cameras.update(nothing, 0.016, level_at(100.0, 30.0));
    CHECK(glm::length(seen(cameras.view(), level_at(100.0, 30.0).position_m) - before) < 1e-9);
}

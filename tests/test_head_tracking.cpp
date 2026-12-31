#include "game/flight_cameras.h"
#include "game/head_tracking.h"
#include "game/pilot_head.h"

#include <catch_amalgamated.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <optional>

using namespace circuit;
using Catch::Matchers::WithinAbs;

namespace {

/// A head turned right, then nodded up, then tilted right, as a person does it, facing any way in the room.
glm::dquat head(double right_deg, double up_deg, double tilt_right_deg, double room_deg = 0.0) {
    return glm::angleAxis(glm::radians(-room_deg - right_deg), glm::dvec3(0.0, 1.0, 0.0)) *
           glm::angleAxis(glm::radians(up_deg), glm::dvec3(1.0, 0.0, 0.0)) *
           glm::angleAxis(glm::radians(-tilt_right_deg), glm::dvec3(0.0, 0.0, 1.0));
}

/// Long enough for the smoothing to end: exp(-1 / 0.04) is 1e-11.
constexpr double kLongS = 1.0;

} // namespace

TEST_CASE("The pilot's head follows the player's, whichever way the room and the headphones face", "[head]") {
    // Rotations about the ears: how far forward the headphones lean.
    for (const double lean_deg : {0.0, 25.0, -20.0}) {
        for (const double room_deg : {0.0, 100.0, -170.0}) {
            CAPTURE(lean_deg, room_deg);
            const glm::dquat worn = glm::angleAxis(glm::radians(lean_deg), glm::dvec3(1.0, 0.0, 0.0));
            game::HeadTracking tracking;
            tracking.update(head(0.0, 0.0, 0.0, room_deg) * worn, 1.0, kLongS);
            CHECK_THAT(tracking.turn().right_rad, WithinAbs(0.0, 1e-9));
            tracking.update(head(30.0, 12.0, -8.0, room_deg) * worn, 1.0, kLongS);
            CHECK_THAT(glm::degrees(tracking.turn().right_rad), WithinAbs(30.0, 1e-6));
            CHECK_THAT(glm::degrees(tracking.turn().up_rad), WithinAbs(12.0, 1e-6));
            CHECK_THAT(glm::degrees(tracking.turn().tilt_right_rad), WithinAbs(-8.0, 1e-6));
        }
    }
}

TEST_CASE("The gain enlarges turning and nodding but not tilting", "[head]") {
    game::HeadTracking tracking;
    tracking.update(head(0.0, 0.0, 0.0), 3.0, kLongS);
    tracking.update(head(20.0, -10.0, 5.0), 3.0, kLongS);
    CHECK_THAT(glm::degrees(tracking.turn().right_rad), WithinAbs(60.0, 1e-6));
    CHECK_THAT(glm::degrees(tracking.turn().up_rad), WithinAbs(-30.0, 1e-6));
    CHECK_THAT(glm::degrees(tracking.turn().tilt_right_rad), WithinAbs(5.0, 1e-6));
}

TEST_CASE("Recentering makes the present direction ahead", "[head]") {
    game::HeadTracking tracking;
    tracking.update(head(0.0, 0.0, 0.0), 1.0, kLongS);
    tracking.update(head(40.0, 0.0, 0.0), 1.0, kLongS);
    tracking.recenter();
    tracking.update(head(40.0, 0.0, 0.0), 1.0, kLongS);
    CHECK_THAT(tracking.turn().right_rad, WithinAbs(0.0, 1e-9));
    tracking.update(head(30.0, 0.0, 0.0), 1.0, kLongS);
    CHECK_THAT(glm::degrees(tracking.turn().right_rad), WithinAbs(-10.0, 1e-6));
}

TEST_CASE("Headphones that are taken off leave the head in the middle", "[head]") {
    game::HeadTracking tracking;
    tracking.update(head(0.0, 0.0, 0.0), 1.0, kLongS);
    tracking.update(head(40.0, 0.0, 0.0), 1.0, kLongS);
    const double before = tracking.turn().right_rad;
    tracking.update(std::nullopt, 1.0, 0.016);
    CHECK(tracking.turn().right_rad > 0.9 * before); // Not at once.
    tracking.update(std::nullopt, 1.0, 100.0);
    CHECK_THAT(tracking.turn().right_rad, WithinAbs(0.0, 1e-9));
    // They come back with another heading, which must not turn the view.
    tracking.update(head(0.0, 0.0, 0.0, 130.0), 1.0, kLongS);
    CHECK_THAT(tracking.turn().right_rad, WithinAbs(0.0, 1e-9));
}

TEST_CASE("The view from the cockpit turns, nods and tilts with the player's head", "[head]") {
    game::PilotHead pilot;
    const glm::dmat4 rest = pilot.body_from_eye();
    pilot.track(head(0.0, 0.0, 0.0), 1.0, kLongS);
    pilot.track(head(30.0, 0.0, 0.0), 1.0, kLongS);
    CHECK(-pilot.body_from_eye()[2].x > 0.4); // Looks to the right,
    pilot.track(head(0.0, 20.0, 0.0), 1.0, kLongS);
    CHECK(-pilot.body_from_eye()[2].y > -rest[2].y + 0.3); // up,
    pilot.track(head(0.0, 0.0, 10.0), 1.0, kLongS);
    CHECK(pilot.body_from_eye()[0].y < -0.1); // and with the right ear down.
    // However large the gain, no further round than with the mouse.
    pilot.track(head(80.0, 0.0, 0.0), 4.0, kLongS);
    CHECK(-pilot.body_from_eye()[2].x > 0.2);
    // R is ahead for both.
    input::InputState reset;
    reset.set_key(input::Key::kR, true);
    pilot.update(reset, 0.016);
    CHECK(pilot.body_from_eye() == rest);
}

// SDL's virtual devices stand in for hardware. Needs SDL but no desktop: only its event queue is used.
#include "engine/platform/controllers.h"
#include "game/control_map.h"

#include <SDL3/SDL.h>
#include <catch_amalgamated.hpp>
#include <string>
#include <utility>
#include <vector>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using input::Axis;
using input::Key;

namespace {

class Session {
public:
    Session() {
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        REQUIRE(SDL_Init(SDL_INIT_GAMEPAD));
    }
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    ~Session() { SDL_Quit(); }
};

SDL_JoystickID attach(SDL_JoystickType type, Uint16 axes, Uint16 buttons) {
    SDL_VirtualJoystickDesc description;
    SDL_INIT_INTERFACE(&description);
    description.type = static_cast<Uint16>(type);
    description.naxes = axes;
    description.nbuttons = buttons;
    description.name = "Test device";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&description);
    REQUIRE(id != 0);
    return id;
}

/// The devices with the keys of a flight that their buttons stand for.
struct Cockpit {
    platform::Controllers controllers;
    input::InputState devices;
    game::ControlMap map;
};

void poll(Cockpit& cockpit, input::InputState& input) {
    cockpit.devices.begin_frame();
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        cockpit.controllers.handle(event, cockpit.devices);
    }
    input = cockpit.map.update(cockpit.devices, {});
}

} // namespace

TEST_CASE("A gamepad moves axes and keys, and centres when unplugged", "[controllers]") {
    const Session session;
    Cockpit controllers;
    input::InputState input;
    const SDL_JoystickID id =
        attach(SDL_JOYSTICK_TYPE_GAMEPAD, SDL_GAMEPAD_AXIS_COUNT, SDL_GAMEPAD_BUTTON_COUNT);
    poll(controllers, input);
    SDL_Joystick* device = SDL_GetJoystickFromID(id);
    REQUIRE(device != nullptr); // Opened by Controllers.

    SDL_SetJoystickVirtualAxis(device, SDL_GAMEPAD_AXIS_LEFTY, SDL_JOYSTICK_AXIS_MAX);
    SDL_SetJoystickVirtualAxis(device, SDL_GAMEPAD_AXIS_LEFTX, SDL_JOYSTICK_AXIS_MIN);
    SDL_SetJoystickVirtualAxis(device, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MAX);
    SDL_SetJoystickVirtualButton(device, SDL_GAMEPAD_BUTTON_NORTH, true);
    poll(controllers, input);
    CHECK(input.axis(Axis::kLeftY) == 1.0F);
    CHECK(input.axis(Axis::kLeftX) == -1.0F);
    CHECK(input.axis(Axis::kRightTrigger) == 1.0F);
    CHECK(input.pressed(Key::kG));
    SDL_SetJoystickVirtualButton(device, SDL_GAMEPAD_BUTTON_EAST, true);
    SDL_SetJoystickVirtualButton(device, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
    poll(controllers, input);
    CHECK(input.pressed(Key::k9));
    CHECK(input.down(Key::kComma));
    CHECK_FALSE(input.down(Key::kPeriod));

    SDL_DetachVirtualJoystick(id);
    poll(controllers, input);
    CHECK(input.axis(Axis::kLeftY) == 0.0F);
    CHECK(input.axis(Axis::kLeftX) == 0.0F);
    CHECK(input.axis(Axis::kRightTrigger) == 0.0F);
    CHECK_FALSE(input.down(Key::kG));
}

TEST_CASE("A joystick has a lever that stays when it is unplugged", "[controllers]") {
    const Session session;
    Cockpit controllers;
    input::InputState input;
    const SDL_JoystickID id = attach(SDL_JOYSTICK_TYPE_FLIGHT_STICK, 4, 4);
    poll(controllers, input);
    SDL_Joystick* device = SDL_GetJoystickFromID(id);
    REQUIRE(device != nullptr);
    CHECK_FALSE(input.axis_moved(Axis::kLever)); // Plugging in must not move the throttle.

    SDL_SetJoystickVirtualAxis(device, 0, SDL_JOYSTICK_AXIS_MAX);
    SDL_SetJoystickVirtualAxis(device, 3, SDL_JOYSTICK_AXIS_MIN); // All the way forward.
    SDL_SetJoystickVirtualButton(device, 0, true);
    poll(controllers, input);
    CHECK(input.axis(Axis::kLeftX) == 1.0F);
    CHECK_THAT(input.axis(Axis::kLever), WithinAbs(1.0, 1e-6));
    CHECK(input.axis_moved(Axis::kLever));
    CHECK(input.down(Key::kB));

    SDL_DetachVirtualJoystick(id);
    poll(controllers, input);
    CHECK(input.axis(Axis::kLeftX) == 0.0F);
    CHECK_FALSE(input.axis_moved(Axis::kLever));
}

TEST_CASE("The hat of a joystick is four buttons", "[controllers]") {
    const Session session;
    SDL_VirtualJoystickDesc description;
    SDL_INIT_INTERFACE(&description);
    description.type = SDL_JOYSTICK_TYPE_FLIGHT_STICK;
    description.nhats = 1;
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&description);
    REQUIRE(id != 0);
    Cockpit cockpit;
    input::InputState input;
    poll(cockpit, input);
    SDL_Joystick* device = SDL_GetJoystickFromID(id);
    REQUIRE(device != nullptr);
    const auto changes = [&] {
        std::vector<std::pair<std::string, bool>> result;
        for (const input::ButtonChange& change : cockpit.devices.button_changes()) {
            result.emplace_back(name_of(change.button), change.down);
        }
        return result;
    };
    using Changes = std::vector<std::pair<std::string, bool>>;
    SDL_SetJoystickVirtualHat(device, 0, SDL_HAT_RIGHTUP);
    poll(cockpit, input);
    CHECK(changes() == Changes{{"Hat up", true}, {"Hat right", true}});
    SDL_SetJoystickVirtualHat(device, 0, SDL_HAT_RIGHT);
    poll(cockpit, input);
    CHECK(changes() == Changes{{"Hat up", false}});
    SDL_DetachVirtualJoystick(id);
    poll(cockpit, input);
    CHECK(changes() == Changes{{"Hat right", false}});
}

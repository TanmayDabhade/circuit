// SDL's virtual devices stand in for hardware. Needs SDL but no desktop: only its event queue is used.
#include "engine/platform/controllers.h"

#include <SDL3/SDL.h>
#include <catch_amalgamated.hpp>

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

void poll(platform::Controllers& controllers, input::InputState& input) {
    input.begin_frame();
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        controllers.handle(event, input);
    }
}

} // namespace

TEST_CASE("A gamepad moves axes and keys, and centres when unplugged", "[controllers]") {
    const Session session;
    platform::Controllers controllers;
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
    platform::Controllers controllers;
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

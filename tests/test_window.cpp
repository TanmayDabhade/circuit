// Opens real windows, so it needs a desktop session. SDL stands in for the user.
#include "engine/platform/platform.h"
#include "engine/platform/window.h"
#include "engine/rendering/renderer.h"

#include <SDL3/SDL.h>
#include <catch_amalgamated.hpp>
#include <chrono>
#include <memory>
#include <thread>
#include <utility>

using namespace circuit;
using namespace std::chrono_literals;
using input::Key;

namespace {

SDL_Window* sdl_window() {
    const std::unique_ptr<SDL_Window*, decltype(&SDL_free)> windows(SDL_GetWindows(nullptr), &SDL_free);
    return windows.get()[0];
}

void press(SDL_Scancode code, bool down, SDL_Keymod modifiers = SDL_KMOD_NONE) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.scancode = code;
    event.key.down = down;
    event.key.mod = modifiers;
    SDL_PushEvent(&event);
}

void send_window_event(SDL_EventType type) {
    SDL_Event event{};
    event.type = type;
    event.window.windowID = SDL_GetWindowID(sdl_window());
    SDL_PushEvent(&event);
}

/// Polls and draws until `done` holds, resizing like the application does. Returns false after five seconds.
template <typename Condition>
bool run_until(platform::Window& window, rendering::Renderer& renderer, input::InputState& input,
               Condition done) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < deadline) {
        if (window.poll(input).pixel_size_changed) {
            renderer.resize(window.pixel_size());
        }
        renderer.draw();
        if (done()) {
            return true;
        }
        std::this_thread::sleep_for(5ms);
    }
    return false;
}

} // namespace

TEST_CASE("A window survives resizing and fullscreen while drawing", "[window]") {
    const auto session = platform::VideoSession::start();
    REQUIRE(session);
    auto created = platform::Window::create("Circuit test", {640, 400}, false);
    REQUIRE(created);
    platform::Window& window = created.value();
    auto made = rendering::Renderer::create({window.native_surface(), window.pixel_size()},
                                            rendering::GraphicsQuality::kLow);
    REQUIRE(made);
    rendering::Renderer& renderer = made.value();
    renderer.set_sun({0.0F, 1.0F, 0.0F});
    input::InputState input;

    const float density = SDL_GetWindowPixelDensity(sdl_window());
    CHECK(window.pixel_size() == glm::uvec2(glm::vec2(640.0F, 400.0F) * density));

    SDL_SetWindowSize(sdl_window(), 500, 350);
    CHECK(run_until(window, renderer, input,
                    [&] { return window.pixel_size() == glm::uvec2(glm::vec2(500.0F, 350.0F) * density); }));
    const auto image = renderer.draw_and_capture();
    REQUIRE(image);
    CHECK(glm::uvec2(image.value().width, image.value().height) == window.pixel_size());

    const auto fullscreen = [&] { return (SDL_GetWindowFlags(sdl_window()) & SDL_WINDOW_FULLSCREEN) != 0; };
    window.toggle_fullscreen();
    CHECK(run_until(window, renderer, input, [&] { return fullscreen(); }));
    SDL_SyncWindow(sdl_window());
    window.toggle_fullscreen();
    CHECK(run_until(window, renderer, input, [&] { return !fullscreen(); }));
}

TEST_CASE("Window events become input", "[window]") {
    const auto session = platform::VideoSession::start();
    REQUIRE(session);
    auto created = platform::Window::create("Circuit test", {320, 240}, false);
    REQUIRE(created);
    platform::Window& window = created.value();
    input::InputState input;
    std::this_thread::sleep_for(200ms);
    window.poll(input); // Creation events.

    press(SDL_SCANCODE_DOWN, true);
    window.poll(input);
    CHECK(input.pressed(Key::kDown));
    window.poll(input);
    CHECK(input.down(Key::kDown));
    CHECK_FALSE(input.pressed(Key::kDown));

    send_window_event(SDL_EVENT_WINDOW_FOCUS_LOST);
    window.poll(input);
    CHECK_FALSE(input.down(Key::kDown));

    for (const auto& [code, key] :
         {std::pair{SDL_SCANCODE_G, Key::kG}, std::pair{SDL_SCANCODE_B, Key::kB},
          std::pair{SDL_SCANCODE_MINUS, Key::kMinus}, std::pair{SDL_SCANCODE_EQUALS, Key::kEquals},
          std::pair{SDL_SCANCODE_LEFTBRACKET, Key::kLeftBracket},
          std::pair{SDL_SCANCODE_RIGHTBRACKET, Key::kRightBracket},
          std::pair{SDL_SCANCODE_COMMA, Key::kComma}, std::pair{SDL_SCANCODE_PERIOD, Key::kPeriod}}) {
        press(code, true);
        window.poll(input);
        CHECK(input.pressed(key));
        press(code, false);
    }

    press(SDL_SCANCODE_F, true, SDL_KMOD_LGUI); // Cmd+F is not F.
    window.poll(input);
    CHECK_FALSE(input.down(Key::kF));

    CHECK_FALSE(window.poll(input).close_requested);
    send_window_event(SDL_EVENT_WINDOW_CLOSE_REQUESTED);
    CHECK(window.poll(input).close_requested);
}

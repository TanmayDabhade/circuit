#include "engine/platform/window.h"

#include "engine/core/log.h"
#include "engine/platform/controllers.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_metal.h>
#include <chrono>
#include <format>
#include <optional>
#include <utility>

namespace circuit::platform {
namespace {

struct WindowDeleter {
    void operator()(SDL_Window* window) const { SDL_DestroyWindow(window); }
};
struct MetalViewDeleter {
    void operator()(void* view) const { SDL_Metal_DestroyView(view); }
};

std::optional<input::Key> key_from_scancode(SDL_Scancode code) {
    using input::Key;
    switch (code) {
    case SDL_SCANCODE_U:
        return Key::kU;
    case SDL_SCANCODE_I:
        return Key::kI;
    case SDL_SCANCODE_H:
        return Key::kH;
    case SDL_SCANCODE_M:
        return Key::kM;
    case SDL_SCANCODE_N:
        return Key::kN;
    case SDL_SCANCODE_C:
        return Key::kC;
    case SDL_SCANCODE_L:
        return Key::kL;
    case SDL_SCANCODE_O:
        return Key::kO;
    case SDL_SCANCODE_J:
        return Key::kJ;
    case SDL_SCANCODE_K:
        return Key::kK;
    case SDL_SCANCODE_V:
        return Key::kV;
    case SDL_SCANCODE_Y:
        return Key::kY;
    case SDL_SCANCODE_TAB:
        return Key::kTab;
    case SDL_SCANCODE_W:
        return Key::kW;
    case SDL_SCANCODE_A:
        return Key::kA;
    case SDL_SCANCODE_S:
        return Key::kS;
    case SDL_SCANCODE_D:
        return Key::kD;
    case SDL_SCANCODE_Q:
        return Key::kQ;
    case SDL_SCANCODE_E:
        return Key::kE;
    case SDL_SCANCODE_R:
        return Key::kR;
    case SDL_SCANCODE_T:
        return Key::kT;
    case SDL_SCANCODE_Z:
        return Key::kZ;
    case SDL_SCANCODE_X:
        return Key::kX;
    case SDL_SCANCODE_UP:
        return Key::kUp;
    case SDL_SCANCODE_DOWN:
        return Key::kDown;
    case SDL_SCANCODE_LEFT:
        return Key::kLeft;
    case SDL_SCANCODE_RIGHT:
        return Key::kRight;
    case SDL_SCANCODE_1:
        return Key::k1;
    case SDL_SCANCODE_2:
        return Key::k2;
    case SDL_SCANCODE_3:
        return Key::k3;
    case SDL_SCANCODE_4:
        return Key::k4;
    case SDL_SCANCODE_5:
        return Key::k5;
    case SDL_SCANCODE_6:
        return Key::k6;
    case SDL_SCANCODE_7:
        return Key::k7;
    case SDL_SCANCODE_8:
        return Key::k8;
    case SDL_SCANCODE_9:
        return Key::k9;
    case SDL_SCANCODE_0:
        return Key::k0;
    case SDL_SCANCODE_F:
        return Key::kF;
    case SDL_SCANCODE_G:
        return Key::kG;
    case SDL_SCANCODE_B:
        return Key::kB;
    case SDL_SCANCODE_MINUS:
        return Key::kMinus;
    case SDL_SCANCODE_EQUALS:
        return Key::kEquals;
    case SDL_SCANCODE_LEFTBRACKET:
        return Key::kLeftBracket;
    case SDL_SCANCODE_RIGHTBRACKET:
        return Key::kRightBracket;
    case SDL_SCANCODE_COMMA:
        return Key::kComma;
    case SDL_SCANCODE_PERIOD:
        return Key::kPeriod;
    case SDL_SCANCODE_F3:
        return Key::kF3;
    case SDL_SCANCODE_F5:
        return Key::kF5;
    case SDL_SCANCODE_F6:
        return Key::kF6;
    case SDL_SCANCODE_F7:
        return Key::kF7;
    case SDL_SCANCODE_F8:
        return Key::kF8;
    case SDL_SCANCODE_F12:
        return Key::kF12;
    case SDL_SCANCODE_LSHIFT:
    case SDL_SCANCODE_RSHIFT:
        return Key::kShift;
    case SDL_SCANCODE_BACKSPACE:
        return Key::kBackspace;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
        return Key::kEnter;
    case SDL_SCANCODE_SPACE:
        return Key::kSpace;
    case SDL_SCANCODE_ESCAPE:
        return Key::kEscape;
    default:
        return std::nullopt;
    }
}

} // namespace

struct Window::Impl {
    std::unique_ptr<SDL_Window, WindowDeleter> window;
    std::unique_ptr<void, MetalViewDeleter> metal_view; ///< macOS only. Destroyed before the window.
    Controllers controllers;
    std::unique_ptr<SDL_Window, WindowDeleter> panel;
};

Window::Window(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Window::Window(Window&&) noexcept = default;
Window::~Window() = default;

core::Result<Window> Window::create(const std::string& title, glm::uvec2 size_points, bool fullscreen) {
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (fullscreen) {
        flags |= SDL_WINDOW_FULLSCREEN;
    }
#if defined(__APPLE__)
    flags |= SDL_WINDOW_METAL;
#endif
    auto impl = std::make_unique<Impl>();
    impl->window.reset(SDL_CreateWindow(title.c_str(), static_cast<int>(size_points.x),
                                        static_cast<int>(size_points.y), flags));
    if (!impl->window) {
        return core::Error{std::format("Could not open a window: {}", SDL_GetError())};
    }
    SDL_SetWindowMinimumSize(impl->window.get(), 320, 240);
#if defined(__APPLE__)
    impl->metal_view.reset(SDL_Metal_CreateView(impl->window.get()));
    if (!impl->metal_view) {
        return core::Error{std::format("This Mac cannot draw with Metal: {}", SDL_GetError())};
    }
#endif
    return Window(std::move(impl));
}

WindowEvents Window::poll(input::InputState& input) {
    input.begin_frame();
    WindowEvents events;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (impl_->controllers.handle(event, input)) {
            continue;
        }
        if (impl_->panel && SDL_GetWindowFromEvent(&event) == impl_->panel.get()) {
            if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                events.panel_closed = true;
            continue;
        }
        switch (event.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            events.close_requested = true;
            break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            events.pixel_size_changed = true;
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            input.release_all(std::chrono::nanoseconds(event.window.timestamp));
            SDL_CaptureMouse(false);
            break;
        case SDL_EVENT_TEXT_INPUT:
            input.add_text(event.text.text);
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (event.key.down && SDL_TextInputActive(impl_->window.get())) {
                if (event.key.key == SDLK_BACKSPACE) {
                    input.add_text("\b");
                } else if (event.key.key == SDLK_V && (event.key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL)) != 0) {
                    const std::unique_ptr<char, decltype(&SDL_free)> pasted(SDL_GetClipboardText(), SDL_free);
                    input.add_text(pasted ? pasted.get() : "");
                }
            }
            // The player can choose Ctrl and Alt as buttons, so they do not spoil others here. Cmd does.
            if (!event.key.down || (event.key.mod & SDL_KMOD_GUI) == 0) {
                input.set_button({input::Button::Device::kKeyboard, static_cast<Uint16>(event.key.scancode)},
                                 event.key.down, std::chrono::nanoseconds(event.key.timestamp));
            }
            // Cmd/Ctrl/Alt combinations belong to the system. Releases always count, or a key could stick.
            if (const auto key = key_from_scancode(event.key.scancode);
                key &&
                (!event.key.down || (event.key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL | SDL_KMOD_ALT)) == 0)) {
                input.set_key(*key, event.key.down, std::chrono::nanoseconds(event.key.timestamp));
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.button == SDL_BUTTON_LEFT) {
                input.set_pointer(glm::vec2(event.button.x, event.button.y) *
                                  SDL_GetWindowPixelDensity(impl_->window.get()));
                input.set_orbit_button(event.button.down);
                SDL_CaptureMouse(event.button.down); // Keep receiving the drag outside the window.
            } else {
                input.set_button({input::Button::Device::kMouse, event.button.button}, event.button.down,
                                 std::chrono::nanoseconds(event.button.timestamp));
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
            input.add_mouse_motion({event.motion.xrel, event.motion.yrel});
            input.set_pointer(glm::vec2(event.motion.x, event.motion.y) *
                              SDL_GetWindowPixelDensity(impl_->window.get()));
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            input.add_wheel(event.wheel.y);
            break;
        default:
            break;
        }
    }
    return events;
}

void Window::hide_panel() {
    impl_->panel.reset();
}
bool Window::show_panel(core::Image image) {
    const auto w = static_cast<int>(image.width);
    const auto h = static_cast<int>(image.height);
    if (w <= 0 || h <= 0 ||
        image.rgba.size() != static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4)
        return false;
    if (!impl_->panel) {
        impl_->panel.reset(SDL_CreateWindow("Circuit   /   Flight instruments", w, h,
                                            SDL_WINDOW_NOT_FOCUSABLE | SDL_WINDOW_ALWAYS_ON_TOP));
        if (!impl_->panel)
            return false;
        int x = 0, y = 0, main_width = 0, main_height = 0;
        if (SDL_GetWindowPosition(impl_->window.get(), &x, &y) &&
            SDL_GetWindowSize(impl_->window.get(), &main_width, &main_height) && main_width >= w &&
            main_height >= h + 48)
            SDL_SetWindowPosition(impl_->panel.get(), x + (main_width - w) / 2, y + main_height - h - 12);
    }

    auto* target = SDL_GetWindowSurface(impl_->panel.get());
    if (!target)
        return false;
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> source(
        SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, image.rgba.data(), w * 4), SDL_DestroySurface);
    return source && SDL_BlitSurfaceScaled(source.get(), nullptr, target, nullptr, SDL_SCALEMODE_NEAREST) &&
           SDL_UpdateWindowSurface(impl_->panel.get());
}

void* Window::native_surface() const {
#if defined(__APPLE__)
    return SDL_Metal_GetLayer(impl_->metal_view.get());
#else
    return SDL_GetPointerProperty(SDL_GetWindowProperties(impl_->window.get()),
                                  SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#endif
}

glm::uvec2 Window::pixel_size() const {
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(impl_->window.get(), &width, &height);
    return {static_cast<unsigned>(width), static_cast<unsigned>(height)};
}

float Window::refresh_rate_hz() const {
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(impl_->window.get()));
    return mode != nullptr && mode->refresh_rate > 0.0F ? mode->refresh_rate : 60.0F;
}

bool Window::hidden() const {
    constexpr SDL_WindowFlags kHidden = SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED;
    return (SDL_GetWindowFlags(impl_->window.get()) & kHidden) != 0;
}

bool Window::fullscreen() const {
    return (SDL_GetWindowFlags(impl_->window.get()) & SDL_WINDOW_FULLSCREEN) != 0;
}

void Window::toggle_fullscreen() {
    if (!SDL_SetWindowFullscreen(impl_->window.get(), !fullscreen())) {
        core::log_warning("Could not change fullscreen: {}", SDL_GetError());
    }
}

void Window::accept_text(bool wanted) {
    SDL_Window* const window = impl_->window.get();
    if (wanted == SDL_TextInputActive(window)) {
        return;
    }
    if (!(wanted ? SDL_StartTextInput(window) : SDL_StopTextInput(window))) {
        core::log_warning("Could not change text input: {}", SDL_GetError());
    }
}

void Window::copy_text(const std::string& text) {
    if (!SDL_SetClipboardText(text.c_str())) {
        core::log_warning("Could not copy to the clipboard: {}", SDL_GetError());
    }
}

void Window::set_title(const std::string& title) {
    SDL_SetWindowTitle(impl_->window.get(), title.c_str());
}

} // namespace circuit::platform

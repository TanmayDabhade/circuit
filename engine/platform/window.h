#pragma once

#include "engine/core/image.h"
#include "engine/core/result.h"
#include "engine/input/input_state.h"

#include <glm/vec2.hpp>
#include <memory>
#include <string>

namespace circuit::platform {

/// What happened to the window since the last poll.
struct WindowEvents {
    bool close_requested = false;
    bool panel_closed = false;
    bool pixel_size_changed =
        false; ///< Also set when the window moves to a display with another pixel density.
};

/// The application window. Use from the main thread, while a VideoSession exists.
class Window {
public:
    static core::Result<Window> create(const std::string& title, glm::uvec2 size_points, bool fullscreen);

    Window(Window&&) noexcept;
    Window& operator=(Window&&) = delete;
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    ~Window();

    /// Handles all waiting operating-system events and brings `input` up to date for this frame.
    WindowEvents poll(input::InputState& input);

    /// The CAMetalLayer on macOS or the HWND on Windows. Valid while the window exists.
    void* native_surface() const;
    glm::uvec2 pixel_size() const;
    float refresh_rate_hz() const;
    /// True when drawing is pointless: minimized or completely hidden.
    bool hidden() const;

    bool show_panel(core::Image image);
    void hide_panel();
    void toggle_fullscreen();
    /// While `wanted`, what is typed arrives as InputState::typed(), and Cmd+V or Ctrl+V pastes.
    void accept_text(bool wanted);
    /// Puts text where other programs can paste it from.
    void copy_text(const std::string& text);
    bool fullscreen() const;
    void set_title(const std::string& title);

private:
    struct Impl;
    explicit Window(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace circuit::platform

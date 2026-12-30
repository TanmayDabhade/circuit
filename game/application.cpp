#include "game/application.h"

#include "engine/core/file.h"
#include "engine/core/fixed_step_scheduler.h"
#include "engine/core/log.h"
#include "engine/platform/platform.h"
#include "engine/platform/window.h"
#include "engine/rendering/renderer.h"
#include "game/airfield_scene.h"
#include "game/flight_controls.h"
#include "game/frame_statistics.h"
#include "game/orbit_camera.h"

#include <chrono>
#include <format>
#include <thread>

namespace circuit::game {
namespace {

using Clock = std::chrono::steady_clock;

constexpr const char* kTitle = "Circuit";
constexpr glm::uvec2 kHeadlessSize{1280, 720};
/// How often to look for events while there is nothing to draw.
constexpr std::chrono::milliseconds kHiddenPollInterval{50};

core::Result<void> save_frame(rendering::Renderer& renderer, const std::filesystem::path& path) {
    const auto image = renderer.draw_and_capture();
    if (!image) {
        return image.error();
    }
    if (const auto saved = platform::save_png(image.value(), path); !saved) {
        return saved.error();
    }
    core::log_info("Saved {}", core::to_utf8(path));
    return {};
}

std::filesystem::path screenshot_path(const std::filesystem::path& folder) {
    const auto now = std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    const auto milliseconds = now.time_since_epoch().count();
    return folder / std::format("circuit-{}.png", milliseconds);
}

/// Draws a fixed number of frames as fast as possible, with the simulation advancing one step per frame, so
/// the result does not depend on the speed of the machine.
core::Result<void> run_headless(const CommandLine& options, rendering::GraphicsQuality quality,
                                const core::ResourceStore& resources) {
    auto renderer = rendering::Renderer::create({nullptr, options.size.value_or(kHeadlessSize)}, quality);
    if (!renderer) {
        return renderer.error();
    }
    auto scene = AirfieldScene::load(renderer.value(), resources);
    if (!scene) {
        return scene.error();
    }
    OrbitCamera camera(scene.value().aircraft_center());
    camera.select_view(options.view);
    renderer.value().set_camera(camera.view());

    const simulation::AircraftControls controls =
        options.held_controls.value_or(simulation::AircraftControls{});
    const int frames = options.frames.value_or(1);
    for (int frame = 1; frame <= frames; ++frame) {
        scene.value().step(controls);
        scene.value().present(1.0);
        const bool last = frame == frames;
        if (last && options.screenshot) {
            if (const auto saved = save_frame(renderer.value(), *options.screenshot); !saved) {
                return saved.error();
            }
        } else if (const auto image = renderer.value().draw_and_capture(); !image) {
            return image.error();
        }
    }
    core::log_info("Drew {} frames off screen", frames);
    return {};
}

core::Result<void> run_windowed(const CommandLine& options, const Settings& settings,
                                rendering::GraphicsQuality quality, const core::ResourceStore& resources,
                                const std::filesystem::path& user_directory) {
    // Declaration order is destruction order reversed: scene, renderer, window, video session.
    const auto session = platform::VideoSession::start();
    if (!session) {
        return session.error();
    }
    auto created_window = platform::Window::create(kTitle, options.size.value_or(settings.window_size),
                                                   settings.fullscreen && !options.size);
    if (!created_window) {
        return created_window.error();
    }
    platform::Window& window = created_window.value();
    auto created_renderer = rendering::Renderer::create(
        {window.native_surface(), window.pixel_size(), window.refresh_rate_hz()}, quality);
    if (!created_renderer) {
        return created_renderer.error();
    }
    rendering::Renderer& renderer = created_renderer.value();
    auto loaded_scene = AirfieldScene::load(renderer, resources);
    if (!loaded_scene) {
        return loaded_scene.error();
    }
    AirfieldScene& scene = loaded_scene.value();
    OrbitCamera camera(scene.aircraft_center());
    camera.select_view(options.view);

    core::FixedStepScheduler scheduler(simulation::kStepsPerSecond);
    FrameStatistics statistics;
    input::InputState input;
    FlightControls flight_controls(scene.flap_settings());
    bool show_statistics = false;
    int frames_drawn = 0;
    const Clock::time_point started = Clock::now();
    Clock::time_point previous = started;

    while (true) {
        const platform::WindowEvents events = window.poll(input);
        if (events.close_requested || input.pressed(input::Key::kEscape)) {
            break;
        }
        if (events.pixel_size_changed) {
            renderer.resize(window.pixel_size());
            core::log_debug("Drawing at {}x{}", window.pixel_size().x, window.pixel_size().y);
        }
        if (input.pressed(input::Key::kF)) {
            window.toggle_fullscreen();
        }
        if (input.pressed(input::Key::kF3)) {
            show_statistics = !show_statistics;
            window.set_title(kTitle);
        }

        const Clock::time_point now = Clock::now();
        const Clock::duration elapsed = now - previous;
        previous = now;

        const auto frame = scheduler.advance(elapsed);
        if (frame.dropped.count() > 0) {
            core::log_debug("Simulation skipped {} ms to catch up",
                            std::chrono::duration_cast<std::chrono::milliseconds>(frame.dropped).count());
        }
        flight_controls.handle_presses(input);
        for (int step = 0; step < frame.steps; ++step) {
            scene.step(options.held_controls.value_or(flight_controls.step(input)));
        }

        // A run with a frame limit is a test and must finish even if another window covers this one.
        if (window.hidden() && !options.frames) {
            std::this_thread::sleep_for(kHiddenPollInterval);
            continue;
        }
        scene.present(frame.interpolation);
        camera.update(input, std::chrono::duration<double>(elapsed).count());
        renderer.set_camera(camera.view());

        const bool last = options.frames && frames_drawn + 1 >= *options.frames;
        if (last && options.screenshot) {
            if (const auto saved = save_frame(renderer, *options.screenshot); !saved) {
                return saved.error();
            }
            break;
        }
        if (input.pressed(input::Key::kF12)) {
            if (const auto saved = save_frame(renderer, screenshot_path(user_directory)); !saved) {
                core::log_warning("{}", saved.error().message);
            }
        }
        if (renderer.draw()) {
            ++frames_drawn;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1)); // The GPU is behind; let it catch up.
        }
        if (const auto summary = statistics.add(elapsed)) {
            core::log_debug("{:.1f} fps, mean {:.2f} ms, worst {:.2f} ms", summary->frames_per_second,
                            summary->mean_ms, summary->worst_ms);
            if (show_statistics) {
                window.set_title(std::format("{} | {:.0f} fps, mean {:.1f} ms, worst {:.1f} ms", kTitle,
                                             summary->frames_per_second, summary->mean_ms,
                                             summary->worst_ms));
            }
        }
        if (last) {
            break;
        }
        // Presentation should wait for the display, but windowed Metal has been seen not to (90 to 110 fps on
        // a 60 Hz screen). This cap sits just above the refresh rate, so it does nothing where the wait
        // works.
        std::this_thread::sleep_until(now +
                                      std::chrono::duration_cast<Clock::duration>(
                                          std::chrono::duration<double>(0.95 / window.refresh_rate_hz())));
    }
    const double seconds = std::chrono::duration<double>(Clock::now() - started).count();
    core::log_info("Closing after {} frames in {:.1f} s ({:.1f} fps)", frames_drawn, seconds,
                   frames_drawn / seconds);
    return {};
}

} // namespace

core::Result<void> run_application(const CommandLine& options, const Settings& settings,
                                   const core::ResourceStore& resources,
                                   const std::filesystem::path& user_directory) {
    const rendering::GraphicsQuality quality = options.quality.value_or(settings.quality);
    return options.headless ? run_headless(options, quality, resources)
                            : run_windowed(options, settings, quality, resources, user_directory);
}

} // namespace circuit::game

#include "game/application.h"
#include "game/flight_sound.h"

#include "engine/core/file.h"
#include "engine/core/fixed_step_scheduler.h"
#include "engine/core/log.h"
#include "engine/platform/audio_output.h"
#include "engine/platform/platform.h"
#include "engine/platform/window.h"
#include "engine/rendering/renderer.h"
#include "game/airfield_scene.h"
#include "game/control_source.h"
#include "game/flight_cameras.h"
#include "game/frame_statistics.h"
#include "game/hud_layer.h"
#include "game/panel.h"
#include "game/step_input.h"

#include <chrono>
#include <cmath>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <variant>

namespace circuit::game {
namespace {

using Clock = std::chrono::steady_clock;

constexpr const char* kTitle = "Circuit";
/// Long enough to read a sentence twice.
constexpr std::chrono::seconds kAnnouncementTime{8};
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

core::Result<ControlSource> create_controls(const CommandLine& options, const AirfieldScene& scene) {
    const simulation::AircraftConfiguration& aircraft = scene.configuration();
    return ControlSource::create(options, aircraft.id, scene.aircraft_sha256(),
                                 static_cast<int>(aircraft.flaps.settings.size()), scene.initial_levers());
}

/// The crash or landing in words, or nothing.
std::string outcome(const Flight& flight) {
    if (flight.crash()) {
        return std::format("{}. Backspace starts again", describe(*flight.crash()));
    }
    if (const auto& landing = flight.landing()) {
        return std::format("Landed: {}, {:.0f} ft/min, {:.0f} m from the centreline, {} points",
                           landing_quality(landing->sink_m_s), landing->sink_m_s * 60.0 / 0.3048,
                           std::abs(landing->centreline_offset_m), landing->score);
    }
    return {};
}

/// Draws a fixed number of frames as fast as possible, with the simulation advancing one step per frame, so
/// the result does not depend on the speed of the machine.
core::Result<void> run_headless(const CommandLine& options, rendering::GraphicsQuality quality,
                                const core::ResourceStore& resources) {
    auto renderer = rendering::Renderer::create({nullptr, options.size.value_or(kHeadlessSize)}, quality);
    if (!renderer) {
        return renderer.error();
    }
    auto scene = AirfieldScene::load(renderer.value(), resources, options.start, options.local_time);
    if (!scene) {
        return scene.error();
    }
    FlightCameras camera(scene.value().aircraft_pose(), [&scene](const glm::dvec3& position_m) {
        return scene.value().ground_height_m(position_m);
    });
    camera.select_view(options.view);

    auto controls = create_controls(options, scene.value());
    if (!controls) {
        return controls.error();
    }
    const input::InputState no_keys;
    const int frames = options.frames.value_or(1);
    for (int frame = 1; frame <= frames; ++frame) {
        scene.value().step(controls.value().next(no_keys));
        if (const auto moved = scene.value().present(1.0)) {
            camera.carry(*moved);
        }
        if (const auto updated = scene.value().update_landscape(Landscape::Wait::kForAllTiles); !updated) {
            return updated.error();
        }
        camera.update(no_keys, simulation::kStepSeconds, scene.value().aircraft_pose());
        renderer.value().set_camera(camera.view());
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
    return controls.value().finish();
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
    auto loaded_scene = AirfieldScene::load(renderer, resources, options.start, options.local_time);
    if (!loaded_scene) {
        return loaded_scene.error();
    }
    AirfieldScene& scene = loaded_scene.value();
    FlightCameras camera(scene.aircraft_pose(), [&scene](const glm::dvec3& position_m) {
        return scene.ground_height_m(position_m);
    });
    camera.select_view(options.view);

    core::FixedStepScheduler scheduler(simulation::kStepsPerSecond);
    FrameStatistics statistics;
    input::InputState input;
    StepInput step_input;
    auto controls = create_controls(options, scene);
    if (!controls) {
        return controls.error();
    }
    const bool jet = std::holds_alternative<simulation::JetParameters>(scene.configuration().engine);
    FlightSound sound(jet ? FlightSound::Engine::kJet : FlightSound::Engine::kPiston);
    // Declared after `sound`, so it is closed first: its thread uses it.
    std::optional<platform::AudioOutput> audio;
    if (settings.volume > 0.0) {
        auto opened = platform::AudioOutput::open(
            FlightSound::kSampleRate, [&sound](std::span<float> samples) { sound.fill(samples); });
        if (opened) {
            audio.emplace(std::move(opened).value());
        } else {
            core::log_warning("There will be no sound. {}", opened.error().message);
        }
    }
    auto created_hud = HudLayer::load(renderer, resources);
    if (!created_hud) {
        return created_hud.error();
    }
    HudLayer& hud = created_hud.value();
    bool show_statistics = false;
    std::string shown_outcome;
    std::string announcement; ///< Shown until announced_until.
    Clock::time_point announced_until = Clock::now();
    Clock::time_point next_message = Clock::now();
    Clock::time_point next_readout = Clock::now();
    bool show_panel = options.view == "cockpit";
    auto next_panel = Clock::now();
    int frames_drawn = 0;
    const Clock::time_point started = Clock::now();
    std::chrono::nanoseconds previous_input_time = platform::input_time();

    while (true) {
        // Read before polling: every key change up to this moment is then in this frame or an earlier one.
        const std::chrono::nanoseconds input_time = platform::input_time();
        const std::chrono::nanoseconds elapsed = input_time - previous_input_time;
        previous_input_time = input_time;
        const Clock::time_point now = Clock::now();

        const platform::WindowEvents events = window.poll(input);
        if (input.pressed(input::Key::k9))
            show_panel = true;
        if (input.pressed(input::Key::kH))
            show_panel = !show_panel;
        if (events.panel_closed)
            show_panel = false;
        if (!show_panel)
            window.hide_panel();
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
            hud.show_statistics(std::nullopt);
        }

        if (input.pressed(input::Key::kBackspace)) {
            if (controls.value().may_restart()) {
                controls.value().restart();
                scene.restart();
                announced_until = now;
                camera.jump_to(scene.aircraft_pose());
                core::log_info("Back to the start");
            } else {
                core::log_warning("There is no restart while a flight is recorded or replayed");
            }
        }

        if (input.pressed(input::Key::kT) && !scene.flight().crash()) {
            announcement = scene.call_tower();
            announced_until = now + kAnnouncementTime;
            next_message = now;
            core::log_info("Tower: {}", announcement);
        }

        const auto frame = scheduler.advance(elapsed);
        if (frame.dropped.count() > 0) {
            core::log_debug("Simulation skipped {} ms to catch up",
                            std::chrono::duration_cast<std::chrono::milliseconds>(frame.dropped).count());
        }
        step_input.queue(input);
        for (int step = 0; step < frame.steps; ++step) {
            const input::InputState& keys =
                step_input.advance_to(input_time - scheduler.step_age(frame, step));
            scene.step(controls.value().next(keys));
        }
        const double volume = scene.flight().crash() ? 0.0 : settings.volume;
        sound.set(sound_state(scene.configuration(), scene.flight().simulation().state(), volume));

        // Twice a second is quick enough to read.
        if (now >= next_message) {
            next_message = now + std::chrono::milliseconds(500);
            if (auto news = outcome(scene.flight()); news != shown_outcome) {
                shown_outcome = std::move(news);
                if (!shown_outcome.empty()) {
                    core::log_info("{}", shown_outcome);
                    announcement = shown_outcome;
                    announced_until = now + kAnnouncementTime;
                }
            }
            // A crash stays; a landing or the tower makes room for the next thing to do.
            const bool announced = scene.flight().crash() || now < announced_until;
            const auto message = announced
                                     ? AirfieldScene::Advice{announcement, scene.flight().crash().has_value()}
                                     : scene.advice();
            hud.show_message(message.text, message.urgent);
        }

        // A run with a frame limit is a test and must finish even if another window covers this one.
        if (window.hidden() && !options.frames) {
            std::this_thread::sleep_for(kHiddenPollInterval);
            continue;
        }
        if (const auto moved = scene.present(frame.interpolation)) {
            camera.carry(*moved);
        }
        if (const auto updated = scene.update_landscape(Landscape::Wait::kNo); !updated) {
            return updated.error();
        }
        if (show_panel && now >= next_panel) {
            show_panel = window.show_panel(instrument_panel(scene.displayed_state()));
            next_panel = now + std::chrono::milliseconds(50);
        }
        if (now >= next_readout) {
            next_readout = now + std::chrono::milliseconds(100);
            hud.show_readout(instruments(scene.displayed_state()));
        }
        hud.update(window.pixel_size());
        camera.update(input, std::chrono::duration<double>(elapsed).count(), scene.aircraft_pose());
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
                hud.show_statistics(summary);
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
    return controls.value().finish();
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

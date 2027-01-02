#include "game/application.h"
#include "game/callouts.h"
#include "game/flight_sound.h"

#include "engine/core/file.h"
#include "engine/core/fixed_step_scheduler.h"
#include "engine/core/log.h"
#include "engine/platform/audio_output.h"
#include "engine/platform/head_tracker.h"
#include "engine/platform/platform.h"
#include "engine/platform/voice_audio.h"
#include "engine/platform/window.h"
#include "engine/rendering/renderer.h"
#include "game/airfield_scene.h"
#include "game/cockpit.h"
#include "game/control_source.h"
#include "game/effects_layer.h"
#include "game/flight_cameras.h"
#include "game/flight_plan.h"
#include "game/frame_statistics.h"
#include "game/hangar_scene.h"
#include "game/hud_layer.h"
#include "game/launch_screen.h"
#include "game/logbook.h"
#include "game/map_layer.h"
#include "game/map_tablet.h"
#include "game/menu.h"
#include "game/multiplayer.h"
#include "game/online_view.h"
#include "game/other_aircraft.h"
#include "game/panel.h"
#include "game/panel_layer.h"
#include "game/radar_circle.h"
#include "game/radio_panel.h"
#include "game/step_input.h"
#include "game/text_entry.h"
#include "game/visor.h"
#include "game/voice_link.h"
#include "world/terrain_function.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <format>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <ratio>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

namespace circuit::game {
namespace {

using Clock = std::chrono::steady_clock;

constexpr const char* kTitle = "Circuit";
/// Long enough to read a sentence twice.
constexpr std::chrono::seconds kAnnouncementTime{8};
constexpr glm::uvec2 kHeadlessSize{1280, 720};
/// What is left of the sound of the aircraft while somebody speaks on the radio. Estimated.
constexpr double kUnderVoice = 0.45;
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
        if (landing->on_deck) {
            const PassGrade grade =
                grade_pass(landing->wire, landing->sink_m_s, landing->centreline_offset_m);
            return std::format("{}: {}, {:.0f} ft/min, {:.1f} m from the centreline, {} points",
                               landing->wire == 0 ? "No wire" : std::format("Wire {}", landing->wire),
                               name_of(grade), landing->sink_m_s * 60.0 / 0.3048,
                               std::abs(landing->centreline_offset_m), landing->score);
        }
        return std::format("Landed: {}, {:.0f} ft/min, {:.0f} m from the centreline, {} points",
                           landing_quality(landing->sink_m_s), landing->sink_m_s * 60.0 / 0.3048,
                           std::abs(landing->centreline_offset_m), landing->score);
    }
    return {};
}

/// For the setup page; empty where no headphones can be followed.
std::string_view describe(platform::HeadTracker::State state) {
    using enum platform::HeadTracker::State;
    switch (state) {
    case kUnsupported:
        break;
    case kNotOffered:
        return "THIS MAC DOES NOT OFFER THE SENSORS";
    case kOff:
        return "AIRPODS PRO, MAX, 3 AND LATER, SOME BEATS";
    case kNeedsFinder:
        return "OPEN CIRCUIT FROM THE FINDER TO USE THIS";
    case kNotAllowed:
        return "ALLOW IT IN SYSTEM SETTINGS, PRIVACY, MOTION";
    case kNoHeadphones:
        return "WAITING FOR HEADPHONES";
    case kTracking:
        return "TRACKING. R LOOKS AHEAD IN THE COCKPIT";
    }
    return {};
}

/// The same during a flight, when head tracking is switched on.
std::string_view flight_message(platform::HeadTracker::State state) {
    using enum platform::HeadTracker::State;
    switch (state) {
    case kUnsupported:
    case kOff:
        break;
    case kNotOffered:
        return "Head tracking: this Mac does not offer the sensors";
    case kNeedsFinder:
        return "Head tracking: open Circuit from the Finder, not from a terminal";
    case kNotAllowed:
        return "Head tracking: allow it in System Settings, Privacy, Motion";
    case kNoHeadphones:
        return "Head tracking: waiting for headphones";
    case kTracking:
        return "Head tracking works. 9 is the cockpit, R looks ahead";
    }
    return {};
}

/// Draws a fixed number of frames as fast as possible, with the simulation advancing one step per frame, so
/// the result does not depend on the speed of the machine.
double hours(std::chrono::minutes since_midnight) {
    return std::chrono::duration<double, std::ratio<3600>>(since_midnight).count();
}

/// Moves the solid cockpit to where the aircraft and its controls are, and shows it if the aircraft is near.
void update_cockpit(Cockpit& cockpit, const AirfieldScene& scene, const HandPositions& hands,
                    const FlightCameras& camera, double local_time_h, double elapsed_s) {
    const AircraftPose& pose = scene.aircraft_pose();
    cockpit.set_visible(scene.in_full_detail());
    CockpitReadings readings = cockpit_readings(scene.configuration(), scene.displayed_state(), hands,
                                                scene.loadout(), scene.wind_ecef_m_s());
    readings.armed = scene.combat().armed();
    readings.runway = scene.runway_sight();
    scene.navigator().show_route(scene.displayed_state(), readings);
    readings.bay_opening = scene.bay_opening();
    cockpit.update(glm::translate(glm::dmat4(1.0), pose.position_m) * glm::mat4_cast(pose.render_from_body),
                   readings, local_time_h,
                   camera.pilot() != nullptr ? std::optional(camera.pilot()->body_from_eye()) : std::nullopt,
                   elapsed_s);
}

/// Above the sea.
double camera_height_m(const AirfieldScene& scene, const rendering::CameraView& camera) {
    const glm::dvec3 eye_m(camera.render_from_camera[3]);
    return simulation::geodetic_from_ecef(scene.render_frame().position_to_ecef(eye_m)).height_m;
}

core::Result<void> run_headless(const CommandLine& options, const FlightPlan& plan,
                                rendering::GraphicsQuality quality, const core::ResourceStore& resources) {
    auto renderer = rendering::Renderer::create({nullptr, options.size.value_or(kHeadlessSize)}, quality);
    if (!renderer) {
        return renderer.error();
    }
    auto scene = AirfieldScene::load(renderer.value(), resources, plan);
    if (!scene) {
        return scene.error();
    }
    const CockpitDesign& design = cockpit_design(plan.aircraft_id);
    FlightCameras camera(
        scene.value().aircraft_pose(),
        [&scene](const glm::dvec3& position_m) { return scene.value().ground_height_m(position_m); },
        design.eye_body_m);
    camera.select_view(options.view);

    auto controls = create_controls(options, scene.value());
    if (!controls) {
        return controls.error();
    }
    auto cockpit = Cockpit::load(renderer.value(), resources, design);
    if (!cockpit) {
        return cockpit.error();
    }
    const input::InputState no_keys;
    const int frames = options.frames.value_or(1);
    for (int frame = 1; frame <= frames; ++frame) {
        const simulation::AircraftControls commands = controls.value().next(no_keys);
        scene.value().step(commands);
        if (const auto moved = scene.value().present(1.0)) {
            camera.carry(*moved);
        }
        if (const auto updated = scene.value().update_landscape(Landscape::Wait::kForAllTiles); !updated) {
            return updated.error();
        }
        camera.update(no_keys, simulation::kStepSeconds, scene.value().aircraft_pose());
        renderer.value().set_camera(camera.view());
        const Gloom sky = gloom(plan.clouds, camera_height_m(scene.value(), camera.view()));
        renderer.value().set_gloom(sky.shade, sky.haze_per_m);
        scene.value().choose_detail();
        update_cockpit(cockpit.value(), scene.value(), HandPositions::at(commands), camera,
                       hours(plan.local_time), simulation::kStepSeconds);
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

/// One key each, as in the old simulator.
struct QuickCall {
    input::Key key;
    std::string_view text;
};
constexpr std::array<QuickCall, 4> kQuickCalls{{{input::Key::kF5, "Ready"},
                                                {input::Key::kF6, "Taking off"},
                                                {input::Key::kF7, "On final"},
                                                {input::Key::kF8, "Good flight!"}}};

/// The sky of a game with others is one number: the clouds, and this many times the wind.
constexpr unsigned kCloudKinds = 16;

/// Where the player goes next.
enum class Next { kLaunchScreen, kFlight, kQuit };

/// The application with a window: what stays while flights come and go. Each flight and each launch screen
/// has a renderer of its own, because a renderer keeps everything it has loaded and one graphics quality.
class WindowedGame {
public:
    WindowedGame(const CommandLine& options, const Settings& settings, const core::ResourceStore& resources,
                 const std::filesystem::path& user_directory,
                 const std::optional<std::filesystem::path>& settings_file, platform::Window& window,
                 LaunchScreen& launch, Logbook& logbook,
                 const std::optional<std::filesystem::path>& logbook_file,
                 const world::TerrainFunction& world)
        : options_(&options), resources_(&resources), user_directory_(&user_directory),
          settings_file_(&settings_file), window_(&window), launch_(&launch), logbook_(&logbook),
          logbook_file_(&logbook_file), world_(&world), menu_(launch.settings()), saved_settings_(settings),
          saved_logbook_(logbook) {}

    core::Result<void> run();

private:
    /// The choices alone, without a world behind them, so it is there at once and answers at once. The 3D
    /// model is loaded when its page is opened.
    core::Result<Next> launch_screen();
    core::Result<Next> fly();
    void save_changes();
    void host() {
        multiplayer_.host(
            profile(), conditions(),
            {.routers = net::PortMapping::usual(net::home_ip()), .address = options_->public_address});
    }
    /// What the player chose, for the others.
    net::Profile profile() const;
    net::Conditions conditions() const;
    void update_multiplayer();
    /// With the place, time and ship of the game with others, if there is one.
    FlightPlan shared_plan();

    /// Names over the other aircraft, the latest messages and the roster.
    /// Flames, mist, trails and smoke.
    void show_effects(EffectsLayer& effects, const AirfieldScene& scene, const OtherAircraft& other_aircraft,
                      std::span<const OtherPilot> others, const rendering::CameraView& camera,
                      bool in_cockpit, double rain, double elapsed_s) {
        simulation::AircraftState own = scene.displayed_state();
        own.velocity_ecef_m_s -= scene.wind_ecef_m_s(); // The air makes them.
        if (own.fuel_kg <= 0.0) {
            own.throttle = 0.0; // The lever alone lights nothing.
        }
        std::vector<AirEffects::Jet> jets;
        if (!scene.flight().crash()) {
            jets.push_back({0, &own, &scene.configuration(), &scene.model()});
        }
        other_aircraft.add_jets(others, jets);
        std::optional<glm::dvec3> missile_ecef_m;
        if (scene.combat().flying() && !scene.combat().ground_target()) {
            missile_ecef_m = scene.combat().missile;
        }
        const simulation::LocalFrame& frame = scene.render_frame();
        effects.update(elapsed_s, jets, missile_ecef_m, frame, camera_height_m(scene, camera));
        constexpr double kOutsideCanopyM = 2.5;
        constexpr double kOutsideM = 0.5;
        const glm::dvec3 eye_ecef_m = frame.position_to_ecef(glm::dvec3(camera.render_from_camera[3]));
        effects.update_rain(elapsed_s, rain,
                            simulation::LocalFrame(simulation::geodetic_from_ecef(eye_ecef_m))
                                .vector_to_local(scene.wind_ecef_m_s()),
                            eye_ecef_m, frame, in_cockpit ? kOutsideCanopyM : kOutsideM);
    }

    void show_others(OnlineOverlay& overlay, std::span<const OtherPilot> others, const AirfieldScene& scene,
                     const rendering::CameraView& camera, bool show_roster) const;

    core::Result<rendering::Renderer> create_renderer(rendering::GraphicsQuality quality) const {
        return rendering::Renderer::create(
            {window_->native_surface(), window_->pixel_size(), window_->refresh_rate_hz()}, quality);
    }
    /// Presentation should wait for the display, but windowed Metal has been seen not to (90 to 110 fps on a
    /// 60 Hz screen). This cap sits just above the refresh rate, so it does nothing where the wait works.
    void wait_for_next_frame(Clock::time_point frame_began) const {
        std::this_thread::sleep_until(frame_began +
                                      std::chrono::duration_cast<Clock::duration>(
                                          std::chrono::duration<double>(0.95 / window_->refresh_rate_hz())));
    }

    const CommandLine* options_;
    const core::ResourceStore* resources_;
    const std::filesystem::path* user_directory_;
    const std::optional<std::filesystem::path>* settings_file_;
    platform::Window* window_;
    LaunchScreen* launch_;
    Logbook* logbook_;
    const std::optional<std::filesystem::path>* logbook_file_;
    const world::TerrainFunction* world_;
    Menu menu_;
    platform::HeadTracker head_tracker_; ///< Lives as long as the window, so macOS asks once.
    Settings saved_settings_;
    Logbook saved_logbook_;
    Multiplayer multiplayer_;
    input::InputState input_;
};

core::Result<void> WindowedGame::run() {
    Next next = options_->skip_menu ? Next::kFlight : Next::kLaunchScreen;
    launch_->set_team(options_->team);
    if (options_->host) {
        host();
    } else if (options_->join) {
        launch_->set_invitation(*options_->join);
        multiplayer_.join(*options_->join, profile(), conditions());
    }
    if (options_->host || options_->join) {
        launch_->show(LaunchScreen::Page::kOnline);
    }
    while (next != Next::kQuit) {
        const auto done = next == Next::kFlight ? fly() : launch_screen();
        save_changes();
        if (!done) {
            return done.error();
        }
        next = done.value();
    }
    return {};
}

void WindowedGame::save_changes() {
    if (*logbook_file_ && *logbook_ != saved_logbook_) {
        saved_logbook_ = *logbook_;
        if (const auto saved = save_logbook(*logbook_, **logbook_file_); !saved) {
            core::log_warning("{}", saved.error().message);
        }
    }
    Settings settings = menu_.settings();
    if (options_->quality && settings.quality == *options_->quality) {
        settings.quality = saved_settings_.quality; // That option is for this run only.
    }
    if (!*settings_file_ || settings == saved_settings_) {
        return;
    }
    saved_settings_ = settings;
    if (const auto saved = save_settings(settings, **settings_file_); !saved) {
        core::log_warning("{}", saved.error().message);
    }
}

net::Profile WindowedGame::profile() const {
    return {net::cleaned(logbook_->callsign, net::kMaxNameBytes), launch_->team(),
            launch_->plan().aircraft_id, launch_->plan().airport.ident, multiplayer_.channel()};
}

net::Conditions WindowedGame::conditions() const {
    return {static_cast<std::uint16_t>(launch_->plan().local_time.count()),
            static_cast<std::uint8_t>(static_cast<unsigned>(menu_.settings().clouds) +
                                      kCloudKinds * static_cast<unsigned>(menu_.settings().wind))};
}

void WindowedGame::update_multiplayer() {
    if (net::Client* const client = multiplayer_.client()) {
        client->set_profile(profile());
        client->set_conditions(conditions());
    }
    multiplayer_.update();
}

FlightPlan WindowedGame::shared_plan() {
    FlightPlan plan = launch_->plan();
    plan.clouds = menu_.settings().clouds;
    plan.wind = menu_.settings().wind;
    // After --join with a flight on the command line there was no time yet.
    const auto until = Clock::now() + std::chrono::seconds(5);
    while (multiplayer_.active() && multiplayer_.client()->roster().players.empty() && Clock::now() < until) {
        multiplayer_.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    const net::Client* const client = multiplayer_.client();
    if (client == nullptr || client->roster().players.empty()) {
        return plan;
    }
    plan.slot = client->slot();
    plan.ship_time_s = multiplayer_.game_time_s().value_or(0.0);
    if (!client->leads()) {
        const net::Conditions& shared = client->roster().conditions;
        plan.local_time = std::chrono::minutes(shared.local_time_min);
        const unsigned clouds = shared.clouds % kCloudKinds;
        const unsigned wind = shared.clouds / kCloudKinds;
        if (clouds < kCloudCoverNames.size() && wind < kWindNames.size()) {
            plan.clouds = static_cast<CloudCover>(clouds);
            plan.wind = static_cast<WindStrength>(wind);
        }
    }
    return plan;
}

core::Result<Next> WindowedGame::launch_screen() {
    auto renderer = create_renderer(rendering::GraphicsQuality::kLow);
    if (!renderer) {
        return renderer.error();
    }
    LaunchScreen& launch = *launch_;
    Settings settings = menu_.settings(); // A flight may have changed them.
    settings.fullscreen = window_->fullscreen();
    launch.set_settings(settings);
    std::optional<HangarScene> hangar;
    std::optional<PanelLayer> panels;
    bool microphones_offered = false;
    int frames_on_page = 0;
    while (true) {
        const Clock::time_point now = Clock::now();
        const platform::WindowEvents events = window_->poll(input_);
        if (events.close_requested) {
            return Next::kQuit;
        }
        head_tracker_.listen(launch.settings().head_tracking_gain > 0.0);
        launch.offer_head_tracking(describe(head_tracker_.state()));
        const LaunchScreen::Page page_before = launch.page();
        if (page_before == LaunchScreen::Page::kSetup && !microphones_offered) {
            launch.offer_microphones(platform::Microphone::names()); // Those plugged in by now.
        }
        microphones_offered = page_before == LaunchScreen::Page::kSetup;
        if (page_before == LaunchScreen::Page::kOnline) {
            multiplayer_.look_around();
        }
        update_multiplayer();
        launch.set_online(online_view(multiplayer_));
        const auto action = launch.update(input_, window_->pixel_size());
        window_->accept_text(launch.wants_text());
        menu_.set_settings(launch.settings());
        if (action == LaunchScreen::Action::kHost) {
            host();
        } else if (action == LaunchScreen::Action::kJoin) {
            multiplayer_.join(launch.invitation(), profile(), conditions());
        } else if (action == LaunchScreen::Action::kJoinHere) {
            multiplayer_.join_nearby(launch.nearby(), profile(), conditions());
        } else if (action == LaunchScreen::Action::kLeave) {
            multiplayer_.leave();
        } else if (action == LaunchScreen::Action::kCopyInvitation) {
            window_->copy_text(multiplayer_.code());
        } else if (action == LaunchScreen::Action::kSay) {
            multiplayer_.say(net::Say::Kind::kToAll, launch.take_message());
        }
        if (action == LaunchScreen::Action::kQuit) {
            return Next::kQuit;
        }
        if (action == LaunchScreen::Action::kFly) {
            window_->accept_text(false);
            return Next::kFlight;
        }
        if (action == LaunchScreen::Action::kFullscreen) {
            window_->toggle_fullscreen();
        }
        if (events.pixel_size_changed) {
            renderer.value().resize(window_->pixel_size());
        }
        if (window_->hidden()) {
            std::this_thread::sleep_for(kHiddenPollInterval);
            continue;
        }
        if (!panels) {
            auto loaded = PanelLayer::load(renderer.value(), *resources_, launch.panels().size());
            if (!loaded) {
                return loaded.error();
            }
            panels.emplace(std::move(loaded).value());
        }
        frames_on_page = launch.page() == page_before ? frames_on_page + 1 : 0;
        const bool model_wanted =
            launch.page() == LaunchScreen::Page::kAircraft && launch.aircraft().has_model;
        // The page itself comes first, and the model a moment later.
        if (model_wanted && !hangar && frames_on_page > 2) {
            auto loaded = HangarScene::load(renderer.value(), *resources_);
            if (!loaded) {
                return loaded.error();
            }
            hangar.emplace(std::move(loaded).value());
        }
        if (hangar) {
            hangar->set_visible(model_wanted);
            if (model_wanted) {
                if (const auto updated =
                        hangar->update(launch.aircraft(), launch.plan().loadout, launch.orbit());
                    !updated) {
                    return updated.error();
                }
            }
        }
        panels->update(launch.panels());
        renderer.value().draw();
        wait_for_next_frame(now);
    }
}

void WindowedGame::show_others(OnlineOverlay& overlay, std::span<const OtherPilot> others,
                               const AirfieldScene& scene, const rendering::CameraView& camera,
                               bool show_roster) const {
    constexpr double kTagsToM = 40'000.0;
    constexpr double kNewsS = 12.0;
    overlay.tags.clear();
    for (const OtherPilot& other : others) {
        const double away_m =
            glm::distance(other.state.position_ecef_m, scene.displayed_state().position_ecef_m);
        const auto at =
            in_window(scene.combat_position(other.state.position_ecef_m), camera, window_->pixel_size());
        if (at && away_m < kTagsToM) {
            const AircraftChoice* const type = launch_->flyable(other.aircraft);
            const std::string name = type == nullptr ? std::string() : type->name;
            overlay.tags.push_back(
                {*at, tag_text(other, name.substr(0, name.find(' ')), away_m), other.team});
        }
    }
    overlay.news.clear();
    const double now_s = Multiplayer::now_s();
    for (const Multiplayer::News& each : multiplayer_.news()) {
        if (now_s - each.time_s < (overlay.typed ? 5.0 * kNewsS : kNewsS)) {
            overlay.news.push_back(each);
        }
    }
    const net::Client* const client = multiplayer_.client();
    overlay.show_roster = show_roster && client != nullptr;
    if (client != nullptr) {
        overlay.roster = client->roster();
        overlay.own_id = client->id();
    }
}

core::Result<Next> WindowedGame::fly() {
    const CommandLine& options = *options_;
    platform::Window& window = *window_;
    Menu& menu = menu_;
    input::InputState& input = input_;
    FlightPlan plan = shared_plan();
    if (options.record || options.replay) {
        plan.wind = WindStrength::kCalm; // Recordings do not say what the wind was.
    }

    const Clock::time_point load_began = Clock::now();
    auto created_renderer = create_renderer(menu.settings().quality);
    if (!created_renderer) {
        return created_renderer.error();
    }
    rendering::Renderer& renderer = created_renderer.value();
    auto online_layer = PanelLayer::load(renderer, *resources_, kOnlinePanels); // Under the rest.
    if (!online_layer) {
        return online_layer.error();
    }
    auto map_layer = MapLayer::load(renderer, *resources_); // Before the menu, which covers it.
    if (!map_layer) {
        return map_layer.error();
    }
    auto created_hud = HudLayer::load(renderer, *resources_);
    if (!created_hud) {
        return created_hud.error();
    }
    HudLayer& hud = created_hud.value();
    bool close_requested = false;
    const auto show_progress = [&](std::string_view what) {
        update_multiplayer(); // Or the others would think that this player is gone.
        const platform::WindowEvents events = window.poll(input);
        close_requested = close_requested || events.close_requested;
        if (events.pixel_size_changed) {
            renderer.resize(window.pixel_size());
        }
        menu.open_loading(plan.airport.name,
                          {launch_->aircraft().name,
                           std::format("{}, {}", words_for(plan.start), name_of_time(plan.local_time)),
                           std::format("Loading {} ...", what)});
        hud.update(window.pixel_size(), menu);
        renderer.draw();
    };
    auto loaded_scene = AirfieldScene::load(renderer, *resources_, plan, show_progress);
    if (!loaded_scene) {
        return loaded_scene.error();
    }
    if (close_requested) {
        return Next::kQuit;
    }
    const CockpitDesign& design = cockpit_design(plan.aircraft_id);
    auto loaded_cockpit = Cockpit::load(renderer, *resources_, design);
    if (!loaded_cockpit) {
        return loaded_cockpit.error();
    }
    Cockpit& cockpit = loaded_cockpit.value();
    menu.close();
    AirfieldScene& scene = loaded_scene.value();
    core::log_info("{} at {}, start: {}; loaded in {:.1f} s", scene.configuration().name, plan.airport.name,
                   name_of(plan.start), std::chrono::duration<double>(Clock::now() - load_began).count());
    FlightCameras camera(
        scene.aircraft_pose(),
        [&scene](const glm::dvec3& position_m) { return scene.ground_height_m(position_m); },
        design.eye_body_m);
    camera.select_view(options.view);

    core::FixedStepScheduler scheduler(simulation::kStepsPerSecond);
    FrameStatistics statistics;
    StepInput step_input;
    step_input.resume(input);
    auto controls = create_controls(options, scene);
    if (!controls) {
        return controls.error();
    }
    const bool jet = std::holds_alternative<simulation::JetParameters>(scene.configuration().engine);
    FlightSound sound(jet ? FlightSound::Engine::kJet : FlightSound::Engine::kPiston);
    Callouts calls;
    if (const auto loaded = calls.load(resources_->path("assets/audio")); !loaded)
        return loaded.error();
    bool pull_up = false;
    // Declared after `sound`, so it is closed first: its thread uses it.
    std::optional<platform::AudioOutput> audio;
    bool audio_failed = false;
    const auto open_audio = [&] {
        if (audio || audio_failed) {
            return;
        }
        auto opened =
            platform::AudioOutput::open(FlightSound::kSampleRate, [&sound, &calls](std::span<float> samples) {
                sound.fill(samples);
                calls.mix(samples);
            });
        if (opened) {
            audio.emplace(std::move(opened).value());
        } else {
            audio_failed = true;
            core::log_warning("There will be no sound. {}", opened.error().message);
        }
    };
    if (menu.settings().volume > 0.0) {
        open_audio();
    }
    const auto start_again = [&] {
        controls.value().restart(scene.initial_levers());
        scene.restart();
        camera.jump_to(scene.aircraft_pose());
        core::log_info("Back to the start");
    };
    const input::InputState no_input;
    simulation::AircraftControls commands = scene.initial_levers();
    HandPositions hands = HandPositions::at(commands);
    simulation::AircraftControls shown_commands = commands;
    double local_time_h = hours(plan.local_time);
    bool show_statistics = false;
    std::string shown_outcome;
    std::string announcement; ///< Shown until announced_until.
    Clock::time_point announced_until = Clock::now();
    Visor visor;
    Gloom sky; ///< In the last frame.
    auto head_state = platform::HeadTracker::State::kOff;
    Clock::time_point next_message = Clock::now();
    Clock::time_point next_readout = Clock::now();
    bool show_panel = false;
    LogbookKeeper keeper(*logbook_, plan.airport.ident);
    MapTablet map(*world_, plan.airport);
    Clock::time_point next_map = Clock::now();
    std::vector<MapContact> contacts;
    double radar_range_nm = 20.0;
    core::Image radar_background;
    glm::uvec2 radar_window_px{0};
    auto next_panel = Clock::now();
    int frames_drawn = 0;
    const Clock::time_point started = Clock::now();
    std::chrono::nanoseconds previous_input_time = platform::input_time();
    Next next = Next::kQuit;
    bool arm_clicked = false;
    OtherAircraft other_aircraft(renderer, *resources_);
    auto effects = EffectsLayer::load(renderer, *resources_, cloud_layer(plan.clouds));
    if (!effects) {
        return effects.error();
    }
    OnlineOverlay overlay;
    VoiceLink radio(menu.settings().microphone);
    std::string online_status = multiplayer_.status();
    int landings_told = logbook_->landings;
    Clock::time_point next_traffic = Clock::now();

    while (true) {
        // Read before polling: every key change up to this moment is then in this frame or an earlier one.
        const std::chrono::nanoseconds input_time = platform::input_time();
        const std::chrono::nanoseconds elapsed = input_time - previous_input_time;
        previous_input_time = input_time;
        const Clock::time_point now = Clock::now();

        const platform::WindowEvents events = window.poll(input);
        if (events.close_requested) {
            break;
        }
        update_multiplayer();
        // The frame that opens or closes the menu belongs to it, so no key counts twice. So for the line of
        // a message.
        const bool writing = overlay.typed.has_value();
        if (writing) {
            type_into(*overlay.typed, input.typed(), net::kMaxTextBytes);
            const bool send = input.pressed(input::Key::kEnter);
            if (send && !overlay.typed->empty()) {
                multiplayer_.say(overlay.to_team ? net::Say::Kind::kToTeam : net::Say::Kind::kToAll,
                                 *overlay.typed);
            }
            if (send || input.pressed(input::Key::kEscape) || !multiplayer_.joined()) {
                overlay.typed.reset();
                window.accept_text(false);
                step_input.resume(input);
            }
            input = input.without_keys();
        }
        const bool in_menu = menu.is_open() || input.pressed(input::Key::kEscape);
        if (menu.is_open()) {
            const auto action = menu.update(input, window.pixel_size());
            if (action == Menu::Action::kQuit) {
                break;
            }
            if (action == Menu::Action::kFullscreen) {
                window.toggle_fullscreen();
            }
            if (action == Menu::Action::kVolume && menu.settings().volume > 0.0) {
                open_audio();
            }
            if (action == Menu::Action::kLeaveFlight) {
                next = Next::kLaunchScreen;
                break;
            }
            if (action == Menu::Action::kRestart) {
                start_again();
                announced_until = now;
            }
            if (action == Menu::Action::kRestart || action == Menu::Action::kResume) {
                menu.close();
                save_changes();
                step_input.resume(input);
                next_message = now;
            }
        } else if (input.pressed(input::Key::kEscape)) {
            menu.set_fullscreen(window.fullscreen());
            menu.open_pause(controls.value().may_restart());
            step_input.resume(input); // The flight goes on if there are others, and nobody holds a key.
            hud.show_message({}, false);
        }
        if (!in_menu && input.pressed(input::Key::kM) && !(map.is_open() && input.down(input::Key::kShift))) {
            map.toggle();
            next_map = now;
        }
        if (!in_menu && input.pressed(input::Key::kN)) {
            radar_range_nm = next_radar_range(radar_range_nm);
            next_map = next_readout = now;
        }
        // The radio's panel takes a click on one of its lines.
        const auto clicked_channel = !in_menu && input.clicked() && overlay.radio
                                         ? channel_at(*overlay.radio, input.pointer_px(), window.pixel_size())
                                         : std::nullopt;
        if (clicked_channel) {
            multiplayer_.tune(*clicked_channel);
        }
        const bool map_has_mouse = clicked_channel || (!in_menu && map.update(input, window.pixel_size()));
        if (const auto choice = map.take_choice()) {
            if (choice->airfield) {
                const world::Airfield& there = world_->airfields().at(*choice->airfield);
                scene.set_destination(there, choice->arrival);
                announcement = std::format("Destination {}", there.name);
            } else {
                scene.clear_destination();
                announcement = "No destination";
            }
            announced_until = now + std::chrono::seconds(2);
            next_message = next_map = next_readout = now;
        }
        // With others the flight goes on behind the menu.
        const bool paused = in_menu && !multiplayer_.active();
        const input::InputState flight_input = in_menu         ? no_input
                                               : map_has_mouse ? input.without_mouse()
                                                               : input;
        if (multiplayer_.joined()) {
            if (flight_input.pressed(input::Key::kEnter) || flight_input.pressed(input::Key::kY)) {
                overlay.typed = "";
                overlay.to_team = flight_input.pressed(input::Key::kY);
                window.accept_text(true);
                step_input.resume(input);
            }
            if (flight_input.pressed(input::Key::kL)) {
                multiplayer_.tune(next_channel(multiplayer_.channel()));
            }
            for (const QuickCall& call : kQuickCalls) {
                if (flight_input.pressed(call.key)) {
                    multiplayer_.say(net::Say::Kind::kToAll,
                                     std::format("{}, {}", call.text, scene.navigator().airfield().ident));
                }
            }
        }
        if (flight_input.pressed(input::Key::kH))
            show_panel = !show_panel;
        if (events.panel_closed)
            show_panel = false;
        if (!show_panel)
            window.hide_panel();
        if (events.pixel_size_changed) {
            renderer.resize(window.pixel_size());
            core::log_debug("Drawing at {}x{}", window.pixel_size().x, window.pixel_size().y);
        }
        if (flight_input.pressed(input::Key::kU) || flight_input.pressed(input::Key::kSpace)) {
            if (options.record || options.replay || scene.displayed_state().on_ground || !jet ||
                (scene.combat().armed() && flight_input.pressed(input::Key::kU))) {
                announcement = options.record || options.replay
                                   ? "Combat unavailable during recording or replay"
                               : !jet                              ? "Jets only"
                               : scene.displayed_state().on_ground ? "Airborne only"
                                                                   : "Master safe";
                announced_until = now + std::chrono::seconds(2);
            } else
                announced_until = now;
            next_message = now;
        }
        if (flight_input.pressed(input::Key::kO)) {
            announcement = !scene.toggle_bays() ? "This aircraft has no weapon bays"
                           : scene.bays_open()  ? "Weapon bays open"
                                                : "Weapon bays shut";
            announced_until = now + std::chrono::seconds(2);
            next_message = now;
        }
        if (flight_input.pressed(input::Key::kF)) {
            window.toggle_fullscreen();
        }
        if (input.pressed(input::Key::kF3)) {
            show_statistics = !show_statistics;
            hud.show_statistics(std::nullopt);
        }

        if (flight_input.pressed(input::Key::kBackspace)) {
            if (controls.value().may_restart()) {
                start_again();
                announced_until = now;
            } else {
                core::log_warning("There is no restart while a flight is recorded or replayed");
            }
        }

        if (flight_input.pressed(input::Key::kT) && !scene.flight().crash()) {
            std::vector<simulation::AircraftState> traffic;
            for (const OtherPilot& other : multiplayer_.pilots()) {
                traffic.push_back(other.state);
            }
            const auto reply = scene.call_tower(traffic);
            announcement = reply.text;
            calls.tower(reply.clearance);
            sound.open_radio();
            announced_until = now + kAnnouncementTime;
            next_message = now;
            core::log_info("Tower: {}", announcement);
        }

        // A click on a switch works it, one on the gear handle moves the gear. Anywhere else it only turns
        // the head, which is up to the camera.
        if (!input.orbit_button()) {
            if (const auto released = cockpit.release(); !released) {
                return released.error();
            }
        }
        if (const PilotHead* const pilot = camera.pilot(); pilot != nullptr && flight_input.clicked()) {
            const auto target = cockpit_target(design, pilot->eye_body_m(),
                                               pilot->direction_body(input.pointer_px(), window.pixel_size()),
                                               hands.gear_handle);
            if (target && target->gear_handle) {
                controls.value().toggle_gear();
            } else if (target && target->item == hook_switch(design)) {
                controls.value().toggle_hook();
            } else if (target) {
                if (design.items[target->item].master_arm) {
                    arm_clicked = !arm_clicked;
                } else if (const auto pressed = cockpit.press(target->item); !pressed) {
                    return pressed.error();
                }
            }
        }

        const auto frame = scheduler.advance(paused ? std::chrono::nanoseconds(0) : elapsed);
        if (frame.dropped.count() > 0) {
            core::log_debug("Simulation skipped {} ms to catch up",
                            std::chrono::duration_cast<std::chrono::milliseconds>(frame.dropped).count());
        }
        if (in_menu)
            arm_clicked = false;
        step_input.queue(flight_input);
        for (int step = 0; step < frame.steps; ++step) {
            const input::InputState& keys =
                step_input.advance_to(input_time - scheduler.step_age(frame, step));
            commands = controls.value().next(keys);
            CombatInput combat{};
            if (jet && !options.record && !options.replay && !in_menu) {
                combat = CombatInput::from_keys(keys, arm_clicked, scene.combat().armed());
            }
            arm_clicked = false;
            const bool locked = scene.combat().locked();
            const bool away = scene.combat().flying();
            scene.step(commands, combat);
            if (!locked && scene.combat().locked())
                sound.acquired();
            if (!away && scene.combat().flying()) {
                if (scene.combat().ground_target())
                    calls.bombs_away();
                else
                    sound.launched();
            }
            if (away != scene.combat().flying() || combat.fire) {
                next_message = now;
                if (away && !scene.combat().flying() && scene.combat().armed()) {
                    announcement = scene.combat().flash() ? "TARGET HIT" : "MISS";
                    announced_until = now + std::chrono::seconds(1);
                }
            }
            if (!options.replay) { // Somebody else's flight, or an old one.
                const Flight& flight = scene.flight();
                keeper.set_airport(scene.navigator().airfield().ident);
                keeper.step({flight.simulation().state().on_ground, flight.has_flown(),
                             flight.crash().has_value(), flight.landing()},
                            simulation::kStepSeconds);
            }
        }
        multiplayer_.fly(scene.flight().simulation().state(), scene.bay_opening(),
                         scene.flight().crash().has_value(), frame.steps);
        if (logbook_->landings != landings_told) {
            landings_told = logbook_->landings;
            multiplayer_.say(net::Say::Kind::kLanding, logbook_->recent.back().airport,
                             logbook_->recent.back().score);
        }
        if (const auto ship_time_s = multiplayer_.game_time_s()) {
            scene.set_ship_time(*ship_time_s);
        }
        if (std::string status = multiplayer_.status(); status != online_status) {
            const net::Client* const client = multiplayer_.client();
            online_status = std::move(status);
            if (client == nullptr || client->status() == net::Client::Status::kReconnecting) {
                announcement = online_status;
                announced_until = now + kAnnouncementTime;
                next_message = now;
            }
        }
        std::vector<OtherPilot> others = multiplayer_.pilots();
        for (OtherPilot& other : others) {
            if (launch_->flyable(other.aircraft) == nullptr) {
                other.aircraft = "f16c"; // From another game, or made up.
            }
        }
        if (now >= next_traffic && now >= announced_until) {
            next_traffic = now + std::chrono::seconds(1);
            if (auto traffic = traffic_warning(scene.flight().simulation().state(), others)) {
                announcement = std::move(*traffic);
                announced_until = now + std::chrono::seconds(4);
                next_message = now;
            }
        }
        if (commands.speed_brake != shown_commands.speed_brake ||
            commands.hook_down != shown_commands.hook_down) {
            const auto& has = scene.configuration();
            if (commands.hook_down != shown_commands.hook_down) {
                announcement = !has.hook            ? "This aircraft has no hook"
                               : commands.hook_down ? "Hook down"
                                                    : "Hook up";
            } else {
                announcement = !has.speed_brake       ? "This aircraft has no speed brake"
                               : commands.speed_brake ? "Speed brake out"
                                                      : "Speed brake in";
            }
            announced_until = now + std::chrono::seconds(2);
            next_message = now;
        }
        shown_commands = commands;
        if (const auto shown = cockpit.show_hook(commands.hook_down); !shown) {
            return shown.error();
        }
        const double volume = paused || scene.flight().crash() ? 0.0 : menu.settings().volume;
        if (std::string news =
                radio.update(multiplayer_, multiplayer_.joined() && flight_input.down(input::Key::kC),
                             menu.settings().volume, std::chrono::duration<double>(elapsed).count());
            !news.empty()) {
            announcement = std::move(news);
            announced_until = now + std::chrono::seconds(2);
        }
        // The aircraft makes room for a voice.
        SoundState heard = sound_state(scene.configuration(), scene.flight().simulation().state(),
                                       radio.hears() ? kUnderVoice * volume : volume, scene.wind_ecef_m_s());
        heard.rain = sky.rain;
        heard.helmet = camera.pilot() != nullptr ? 1.0 : 0.0;
        sound.set(heard);
        if (!in_menu && now >= next_message)
            pull_up = scene.pull_up();
        calls.update(volume, scene.combat().locked() && !scene.combat().ground_target(),
                     scene.combat().tracked(), pull_up);

        if (const auto shown = cockpit.show_arm(scene.combat().armed()); !shown) {
            return shown.error();
        }

        // Twice a second is quick enough to read.
        if (!in_menu && now >= next_message) {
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
        scene.move_bays(paused ? 0.0 : std::chrono::duration<double>(elapsed).count());
        if (const auto moved = scene.present(frame.interpolation)) {
            camera.carry(*moved);
        }
        if (const auto updated = scene.update_landscape(Landscape::Wait::kNo); !updated) {
            return updated.error();
        }
        if (const auto drawn = other_aircraft.update(others, scene.render_frame()); !drawn) {
            return drawn.error();
        }
        if (show_panel && now >= next_panel) {
            show_panel = window.show_panel(instrument_panel(scene.displayed_state(), scene.wind_ecef_m_s()));
            next_panel = now + std::chrono::milliseconds(50);
        }
        const bool map_due = now >= next_map;
        if (map_due) {
            next_map = now + std::chrono::milliseconds(200);
            contacts.clear();
            if (scene.combat().target_visible()) {
                simulation::AircraftState opponent;
                opponent.position_ecef_m = scene.combat().target;
                opponent.ecef_from_body = scene.combat().attitude;
                const auto point = ownship(opponent);
                contacts.push_back({scene.combat().ground_target() ? "RANGE" : "BANDIT", point.position_km,
                                    point.heading_rad, point.altitude_ft, Side::kRed});
            }
            for (const OtherPilot& other : others) {
                const Ownship there = ownship(other.state);
                contacts.push_back({other.name, there.position_km, there.heading_rad, there.altitude_ft,
                                    other.team == net::Team::kBlue ? Side::kBlue : Side::kRed});
            }
            const world::FieldFrame& ship = scene.carrier().ship;
            contacts.push_back({.callsign = "CVN",
                                .position_km = world::map_from_geodetic(
                                    simulation::geodetic_from_ecef(ship.position_to_ecef(glm::dvec3(0.0)))),
                                .heading_rad = ship.heading_rad(),
                                .side = Side::kBlue,
                                .ship = true});
            map.show(ownship(scene.displayed_state()), contacts);
        }
        map.show_route(scene.navigator().route());
        if (now >= next_readout) {
            next_readout = now + std::chrono::milliseconds(100);
            hud.show_readout(instruments(scene.displayed_state(), scene.wind_ecef_m_s()));
            if (radar_window_px != window.pixel_size()) {
                radar_window_px = window.pixel_size();
                radar_background = radar_glass(radar_window_px);
            }
            // The tablet needs its place, and has a map of its own.
            hud.show_radar(radar_range_nm > 0.0 && !map.is_open()
                               ? std::optional(radar_image({ownship(scene.displayed_state()), contacts,
                                                            world_->airfields(), scene.navigator().route(),
                                                            radar_range_nm},
                                                           radar_background, radar_window_px))
                               : std::nullopt);
        }
        map_layer.value().update(window.pixel_size(), map, map_due);
        hud.update(window.pixel_size(), menu);
        const double head_gain = menu.settings().head_tracking_gain;
        head_tracker_.listen(head_gain > 0.0);
        if (const auto state = head_tracker_.state(); !in_menu && state != head_state) {
            head_state = state;
            if (const std::string_view message = flight_message(state); !message.empty()) {
                announcement = message;
                announced_until = now + kAnnouncementTime;
                next_message = now;
            }
        }
        camera.track_head(head_gain > 0.0 ? head_tracker_.attitude() : std::nullopt, head_gain,
                          std::chrono::duration<double>(elapsed).count());
        camera.update(flight_input, std::chrono::duration<double>(elapsed).count(), scene.aircraft_pose());
        if (flight_input.pressed(input::Key::kV) && camera.pilot() != nullptr) {
            visor.toggle();
            announcement = visor.is_down() ? "Visor down" : "Visor up";
            announced_until = now + std::chrono::seconds(2);
            next_message = now;
        }
        visor.update(menu.settings().tinted_visor, camera.pilot() != nullptr,
                     std::chrono::duration<double>(elapsed).count());
        scene.set_canopy_glass(!visor.hides_canopy());
        renderer.set_light_transmission(visor.transmission());
        renderer.set_camera(camera.view());
        sky = gloom(plan.clouds, camera_height_m(scene, camera.view()));
        renderer.set_gloom(sky.shade, sky.haze_per_m);
        hud.show_combat(scene, camera.view(), !in_menu && !map.is_open());
        show_others(overlay, others, scene, camera.view(), !in_menu && input.down(input::Key::kTab));
        overlay.radio.reset();
        if (multiplayer_.joined() && !in_menu) {
            const float capital = hud_capital_px(window.pixel_size());
            // Below the round map, or beside the tablet and high, where it hides only sky.
            const glm::vec2 at =
                map.is_open() ? glm::vec2(map.right_px(window.pixel_size()) + capital, 6.0F * capital)
                              : glm::vec2(capital, 1.5F * capital + radar_size_px(window.pixel_size()).y);
            overlay.radio = radio.view(multiplayer_, at);
        }
        online_layer.value().update(online_panels(overlay, window.pixel_size()));
        scene.choose_detail();
        const double elapsed_s = paused ? 0.0 : std::chrono::duration<double>(elapsed).count();
        show_effects(effects.value(), scene, other_aircraft, others, camera.view(), camera.pilot() != nullptr,
                     sky.rain, elapsed_s);
        hands.follow(commands, elapsed_s);
        local_time_h += elapsed_s / 3600.0;
        update_cockpit(cockpit, scene, hands, camera, local_time_h, elapsed_s);

        const bool last = options.frames && frames_drawn + 1 >= *options.frames;
        if (last && options.screenshot) {
            if (const auto saved = save_frame(renderer, *options.screenshot); !saved) {
                return saved.error();
            }
            break;
        }
        if (input.pressed(input::Key::kF12)) {
            if (const auto saved = save_frame(renderer, screenshot_path(*user_directory_)); !saved) {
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
        wait_for_next_frame(now);
    }
    const double seconds = std::chrono::duration<double>(Clock::now() - started).count();
    core::log_info("The flight ends after {} frames in {:.1f} s ({:.1f} fps)", frames_drawn, seconds,
                   frames_drawn / seconds);
    window.hide_panel();
    window.accept_text(false);
    if (const auto finished = controls.value().finish(); !finished) {
        return finished.error();
    }
    return next;
}

core::Result<void> run_windowed(const CommandLine& options, const Settings& settings, const FlightPlan& plan,
                                const world::TerrainFunction& world, const core::ResourceStore& resources,
                                const std::filesystem::path& user_directory,
                                const std::optional<std::filesystem::path>& settings_file) {
    auto aircraft = load_aircraft_choices(resources.path("assets/aircraft"));
    if (!aircraft) {
        return aircraft.error();
    }
    const auto session = platform::VideoSession::start(); // Outlives the window.
    if (!session) {
        return session.error();
    }
    auto window = platform::Window::create(kTitle, options.size.value_or(settings.window_size),
                                           settings.fullscreen && !options.size);
    if (!window) {
        return window.error();
    }
    Settings used = settings;
    used.quality = options.quality.value_or(settings.quality);
    // A damaged logbook stays as it is for the player to mend, and this run goes unrecorded.
    std::optional<std::filesystem::path> logbook_file = user_directory / "logbook.cfg";
    Logbook logbook;
    if (auto loaded = load_logbook(*logbook_file)) {
        logbook = std::move(loaded).value();
    } else {
        core::log_warning("{}", loaded.error().message);
        logbook_file.reset();
    }
    LaunchScreen launch(used, plan, std::move(aircraft).value(), world, logbook);
    return WindowedGame(options, settings, resources, user_directory, settings_file, window.value(), launch,
                        logbook, logbook_file, world)
        .run();
}

} // namespace

core::Result<void> run_application(const CommandLine& options, const Settings& settings,
                                   const core::ResourceStore& resources,
                                   const std::filesystem::path& user_directory,
                                   const std::optional<std::filesystem::path>& settings_file) {
    const auto world = world::TerrainFunction::load(resources.path("assets/world"));
    if (!world) {
        return world.error();
    }
    auto plan = flight_plan(options, world.value().airfields());
    if (!plan) {
        return plan.error();
    }
    plan.value().clouds = settings.clouds;
    plan.value().wind = settings.wind;
    return options.headless
               ? run_headless(options, plan.value(), options.quality.value_or(settings.quality), resources)
               : run_windowed(options, settings, plan.value(), world.value(), resources, user_directory,
                              settings_file);
}

} // namespace circuit::game

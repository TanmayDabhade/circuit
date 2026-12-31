#include "game/control_source.h"

#include "engine/core/file.h"
#include "engine/core/log.h"

#include <format>
#include <utility>

namespace circuit::game {
namespace {

const aircraft::Loadout& usual_loadout(const CommandLine& options) {
    return aircraft::loadout_presets(options.loadout.carriage()).front().loadout;
}

/// "air" at the default airport, "air@BSTR" elsewhere; "air+clean" with another loadout.
std::string start_name(const CommandLine& options) {
    std::string name(name_of(options.start));
    if (options.airport != CommandLine{}.airport) {
        name += "@" + options.airport;
    }
    if (options.loadout != usual_loadout(options)) {
        name += "+" + aircraft::text_of(options.loadout);
    }
    return name;
}

} // namespace

core::Result<ControlSource> ControlSource::create(const CommandLine& options, const std::string& aircraft_id,
                                                  const std::string& aircraft_sha256, int flap_settings,
                                                  const simulation::AircraftControls& levers) {
    ControlSource source(flap_settings, levers);
    if (options.held_controls) {
        source.held_ = levers;
        source.held_->pitch = options.held_controls->pitch;
        source.held_->roll = options.held_controls->roll;
        source.held_->yaw = options.held_controls->yaw;
    }
    if (options.replay) {
        auto replay = load_recording(*options.replay);
        if (!replay) {
            return replay.error();
        }
        if (replay.value().aircraft_id() != aircraft_id ||
            replay.value().aircraft_sha256() != aircraft_sha256) {
            return core::Error{
                std::format("{} was recorded with '{}' and other aircraft data than this '{}', so it "
                            "would not repeat the flight",
                            core::to_utf8(*options.replay), replay.value().aircraft_id(), aircraft_id)};
        }
        if (replay.value().start() != start_name(options)) {
            const std::string& start = replay.value().start();
            const std::size_t plus = start.find('+');
            const std::string place = start.substr(0, plus);
            const std::size_t at = place.find('@');
            return core::Error{std::format(
                "{} starts elsewhere or with other stores; add --start {} --airport {} --loadout {}",
                core::to_utf8(*options.replay), place.substr(0, at),
                at == std::string::npos ? CommandLine{}.airport : place.substr(at + 1),
                plus == std::string::npos ? aircraft::text_of(usual_loadout(options))
                                          : start.substr(plus + 1))};
        }
        source.replay_ = std::move(replay).value();
    }
    if (options.record) {
        source.recording_ = ControlRecording(aircraft_id, aircraft_sha256, start_name(options));
        source.recording_path_ = *options.record;
        // Learn now, not after the flight, that the file cannot be written.
        if (const auto saved = source.finish(); !saved) {
            return saved.error();
        }
    }
    return source;
}

void ControlSource::restart(const simulation::AircraftControls& levers) {
    keyboard_ = FlightControls(flap_settings_, levers);
    if (held_) {
        const simulation::AircraftControls stick = *held_;
        held_ = levers;
        held_->pitch = stick.pitch;
        held_->roll = stick.roll;
        held_->yaw = stick.yaw;
    }
}

simulation::AircraftControls ControlSource::next(const input::InputState& step_keys) {
    simulation::AircraftControls controls;
    if (replay_) {
        if (step_ == replay_->steps()) {
            core::log_info("The recording ended after {} steps; its last commands stay", step_);
        }
        controls = replay_->at(step_);
    } else {
        controls = held_ ? *held_ : keyboard_.step(step_keys);
    }
    ++step_;
    if (recording_) {
        recording_->add(controls);
    }
    return controls;
}

core::Result<void> ControlSource::finish() const {
    if (!recording_) {
        return {};
    }
    return save_recording(*recording_, recording_path_);
}

} // namespace circuit::game

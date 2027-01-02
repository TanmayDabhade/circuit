#pragma once

#include "engine/core/result.h"
#include "engine/input/input_state.h"
#include "game/command_line.h"
#include "game/control_recording.h"
#include "game/flight_controls.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace circuit::game {

/// Decides who flies: a recording, positions held from the command line, or the keyboard. Records the result
/// if asked to.
class ControlSource {
public:
    /// `levers` are the first positions of throttle, flaps and gear.
    /// Fails if a recording cannot be read, belongs to another aircraft or start, or cannot be written.
    static core::Result<ControlSource> create(const CommandLine& options, const std::string& aircraft_id,
                                              const std::string& aircraft_sha256, int flap_settings,
                                              const simulation::AircraftControls& levers);

    /// The commands for the next simulation step. Call exactly once per step.
    simulation::AircraftControls next(const input::InputState& step_keys);

    /// Moves the gear handle, as its key does. Without effect while something else flies.
    void toggle_gear() { keyboard_.toggle_gear(); }
    void toggle_hook() { keyboard_.toggle_hook(); }
    void toggle_engine() { keyboard_.toggle_engine(); }
    void toggle_parking_brake() { keyboard_.toggle_parking_brake(); }
    void next_flaps() { keyboard_.next_flaps(); }
    bool parking_brake() const { return keyboard_.parking_brake(); }

    /// A recording is one flight from its start, so there is no restart while one is made or played.
    bool may_restart() const { return !replay_ && !recording_; }
    /// Puts the levers to the first positions of a new flight. Needs may_restart().
    void restart(const simulation::AircraftControls& levers);

    /// Saves the recording, if there is one.
    core::Result<void> finish() const;

private:
    ControlSource(int flap_settings, const simulation::AircraftControls& levers)
        : flap_settings_(flap_settings), keyboard_(flap_settings, levers) {}

    int flap_settings_;
    FlightControls keyboard_;
    std::optional<simulation::AircraftControls> held_;
    std::optional<ControlRecording> replay_;
    std::optional<ControlRecording> recording_;
    std::filesystem::path recording_path_;
    std::uint64_t step_ = 0;
};

} // namespace circuit::game

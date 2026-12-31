#pragma once

#include "engine/core/result.h"
#include "simulation/aircraft_controls.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::game {

/// The commands of every step of a flight, from its first step. Fed to the same aircraft from the same
/// initial state they give the same flight, bit for bit on the same build and to a tolerance on others.
class ControlRecording {
public:
    /// `aircraft_sha256` is the checksum of the aircraft's definition file: other data would fly differently.
    /// `start` names the initial state.
    ControlRecording(std::string aircraft_id, std::string aircraft_sha256, std::string start);

    void add(const simulation::AircraftControls& controls);

    const std::string& aircraft_id() const { return aircraft_id_; }
    const std::string& aircraft_sha256() const { return aircraft_sha256_; }
    const std::string& start() const { return start_; }
    std::uint64_t steps() const { return steps_; }
    /// The commands of step `step`, counted from 0. After the end the last commands stay. Needs steps() > 0.
    const simulation::AircraftControls& at(std::uint64_t step) const;

    /// The text of a recording file. Numbers keep every bit.
    std::string to_text() const;
    static core::Result<ControlRecording> from_text(std::string_view text, const std::string& name);

private:
    /// Commands rarely change, so only changes are kept.
    struct Change {
        std::uint64_t step = 0;
        simulation::AircraftControls controls;
    };

    std::string aircraft_id_;
    std::string aircraft_sha256_;
    std::string start_;
    std::vector<Change> changes_; ///< Ascending by step; the first is step 0.
    std::uint64_t steps_ = 0;
};

core::Result<void> save_recording(const ControlRecording& recording, const std::filesystem::path& path);
core::Result<ControlRecording> load_recording(const std::filesystem::path& path);

} // namespace circuit::game

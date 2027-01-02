#include "game/control_recording.h"

#include "engine/core/file.h"
#include "simulation/contract_version.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <format>
#include <fstream>
#include <iterator>
#include <locale>
#include <sstream>
#include <utility>

namespace circuit::game {
namespace {

constexpr int kFormatVersion = 4;
constexpr std::string_view kMagic = "circuit-controls";

/// Compares bits, because 0.0 == -0.0 would let a replay differ from the flight.
bool identical(const simulation::AircraftControls& a, const simulation::AircraftControls& b) {
    const auto bits = [](const simulation::AircraftControls& c) {
        return std::array{
            std::bit_cast<std::uint64_t>(c.pitch),      std::bit_cast<std::uint64_t>(c.roll),
            std::bit_cast<std::uint64_t>(c.yaw),        std::bit_cast<std::uint64_t>(c.throttle),
            std::bit_cast<std::uint64_t>(c.brake_left), std::bit_cast<std::uint64_t>(c.brake_right)};
    };
    return bits(a) == bits(b) && a.flap_setting == b.flap_setting && a.gear_down == b.gear_down &&
           a.speed_brake == b.speed_brake && a.hook_down == b.hook_down && a.engine_on == b.engine_on;
}

bool at_end(std::istringstream& line) {
    line >> std::ws;
    return line.eof();
}

} // namespace

ControlRecording::ControlRecording(std::string aircraft_id, std::string aircraft_sha256, std::string start)
    : aircraft_id_(std::move(aircraft_id)), aircraft_sha256_(std::move(aircraft_sha256)),
      start_(std::move(start)) {}

void ControlRecording::add(const simulation::AircraftControls& controls) {
    // The simulation flies sanitized commands; storing those keeps NaN out of the file.
    const simulation::AircraftControls flown = simulation::sanitized(controls);
    if (changes_.empty() || !identical(changes_.back().controls, flown)) {
        changes_.push_back({steps_, flown});
    }
    ++steps_;
}

const simulation::AircraftControls& ControlRecording::at(std::uint64_t step) const {
    const auto next = std::ranges::upper_bound(changes_, step, {}, &Change::step);
    return std::prev(next)->controls;
}

std::string ControlRecording::to_text() const {
    std::string text = std::format(
        "{} {}\ncontract {}\naircraft {} {}\nstart {}\n"
        "# step pitch roll yaw throttle brake_left brake_right flap_setting gear_down speed_brake "
        "hook_down engine_on\n",
        kMagic, kFormatVersion, simulation::kContractVersion, aircraft_id_, aircraft_sha256_, start_);
    for (const auto& [step, c] : changes_) {
        // {} writes the shortest text that reads back as the same double.
        text += std::format("{} {} {} {} {} {} {} {} {} {} {} {}\n", step, c.pitch, c.roll, c.yaw, c.throttle,
                            c.brake_left, c.brake_right, c.flap_setting, c.gear_down ? 1 : 0,
                            c.speed_brake ? 1 : 0, c.hook_down ? 1 : 0, c.engine_on ? 1 : 0);
    }
    text += std::format("end {}\n", steps_);
    return text;
}

core::Result<ControlRecording> ControlRecording::from_text(std::string_view text, const std::string& name) {
    std::istringstream file{std::string(text)};
    int line_number = 0;
    std::istringstream line;
    line.imbue(std::locale::classic());
    const auto next_line = [&] {
        std::string content;
        while (std::getline(file, content)) {
            ++line_number;
            if (!content.empty() && content.back() == '\r') {
                content.pop_back();
            }
            if (!content.empty() && content.front() != '#') {
                line.clear();
                line.str(content);
                return true;
            }
        }
        return false;
    };
    const auto error = [&](std::string_view what) {
        return core::Error{std::format("{}, line {}: {}", name, line_number, what)};
    };

    std::string word;
    int version = 0;
    if (!next_line() || !(line >> word >> version) || word != kMagic || !at_end(line)) {
        return error("this is not a Circuit control recording");
    }
    if (version != kFormatVersion) {
        return error(std::format("recording format {} is not supported, only {}", version, kFormatVersion));
    }
    if (!next_line() || !(line >> word >> version) || word != "contract" || !at_end(line)) {
        return error("expected 'contract VERSION'");
    }
    if (version != simulation::kContractVersion) {
        return error(std::format("recorded with simulation contract {}, but this is version {}", version,
                                 simulation::kContractVersion));
    }
    std::string id;
    std::string sha256;
    if (!next_line() || !(line >> word >> id >> sha256) || word != "aircraft" || !at_end(line)) {
        return error("expected 'aircraft ID SHA256'");
    }

    std::string start;
    if (!next_line() || !(line >> word >> start) || word != "start" || !at_end(line)) {
        return error("expected 'start NAME'");
    }

    ControlRecording recording(id, sha256, start);
    while (next_line()) {
        if (line.str().starts_with("end ")) {
            std::uint64_t steps = 0;
            if (!(line >> word >> steps) || !at_end(line) || steps == 0 || recording.changes_.empty() ||
                steps <= recording.changes_.back().step) {
                return error("the number of steps does not fit the recording");
            }
            if (next_line()) {
                return error("unexpected text after the end");
            }
            recording.steps_ = steps;
            return recording;
        }
        Change change;
        simulation::AircraftControls& c = change.controls;
        int gear = 0;
        int speed_brake = 0;
        int hook = 0;
        int engine = 0;
        if (!(line >> change.step >> c.pitch >> c.roll >> c.yaw >> c.throttle >> c.brake_left >>
              c.brake_right >> c.flap_setting >> gear >> speed_brake >> hook >> engine) ||
            !at_end(line) || (gear != 0 && gear != 1) || (speed_brake != 0 && speed_brake != 1) ||
            (hook != 0 && hook != 1) || (engine != 0 && engine != 1)) {
            return error("expected a step and eleven control positions");
        }
        c.gear_down = gear == 1;
        c.speed_brake = speed_brake == 1;
        c.hook_down = hook == 1;
        c.engine_on = engine == 1;
        if (!identical(c, simulation::sanitized(c))) {
            return error("a control position is out of range");
        }
        if (recording.changes_.empty() ? change.step != 0 : change.step <= recording.changes_.back().step) {
            return error("steps must start at 0 and increase");
        }
        recording.changes_.push_back(change);
    }
    return error("the recording is incomplete: 'end' is missing");
}

core::Result<void> save_recording(const ControlRecording& recording, const std::filesystem::path& path) {
    std::ofstream file(path, std::ios::binary);
    file << recording.to_text();
    file.close();
    if (!file) {
        return core::Error{std::format("Could not write the recording {}", core::to_utf8(path))};
    }
    return {};
}

core::Result<ControlRecording> load_recording(const std::filesystem::path& path) {
    const auto bytes = core::read_file(path);
    if (!bytes) {
        return bytes.error();
    }
    return ControlRecording::from_text(std::string(bytes.value().begin(), bytes.value().end()),
                                       core::to_utf8(path));
}

} // namespace circuit::game

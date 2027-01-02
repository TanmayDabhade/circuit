#pragma once

#include "engine/core/result.h"
#include "game/flight.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::game {

/// How one flight ended.
struct LogEntry {
    std::string airport; ///< Its identifier.
    bool crashed = false;
    double sink_m_s = 0.0;
    double centreline_offset_m = 0.0;
    int score = 0; ///< 0 for a crash.
    /// On the ship, the wire as in Landing. Nothing on a runway.
    std::optional<int> wire = std::nullopt;

    bool operator==(const LogEntry&) const = default;
};

/// What a pilot has done so far, kept beside the settings.
struct Logbook {
    static constexpr std::size_t kRecent = 8;

    std::string callsign = "VIPER 1";
    int sorties = 0;
    int landings = 0;
    int crashes = 0;
    double airborne_s = 0.0;
    int best_score = 0;
    std::vector<LogEntry> recent; ///< The last ones, newest last, at most kRecent.

    bool operator==(const Logbook&) const = default;
};

/// A new logbook if there is no file yet. A damaged file is an error and is left alone.
core::Result<Logbook> load_logbook(const std::filesystem::path& path);
core::Result<void> save_logbook(const Logbook& logbook, const std::filesystem::path& path);

/// The grades of an Air Force check ride: Q-1 qualified, Q-2 qualified with more training to do, Q-3 not
/// qualified.
enum class Qualification { kNotEvaluated, kQ1, kQ2, kQ3 };
/// From the mean score of the recent entries, crashes included. The limits are the game's own.
Qualification qualification(const Logbook& logbook);
std::string_view name_of(Qualification qualification);
std::string_view meaning_of(Qualification qualification);
std::optional<double> mean_score(const Logbook& logbook);

/// What fighter squadrons call their pilots, by experience. What it takes is the game's own.
struct PilotLevel {
    std::string_view name;
    int sorties = 0;
    int landings = 0;
    double hours = 0.0;
};
const PilotLevel& pilot_level(const Logbook& logbook);
/// Null at the top.
const PilotLevel* next_level(const Logbook& logbook);

/// Writes a flight into the logbook while it goes on.
class LogbookKeeper {
public:
    /// What the logbook calls the ship, in place of an airport.
    static constexpr std::string_view kShip = "CVN";

    /// `logbook` must outlive it.
    LogbookKeeper(Logbook& logbook, std::string airport);

    struct Moment {
        bool on_ground = false;
        bool has_flown = false; ///< See Flight.
        bool crashed = false;
        std::optional<Landing> landing;
    };
    /// Where the next landing would be.
    void set_airport(const std::string& airport) { airport_ = airport; }

    /// After every step of the simulation. True if there is something worth saving at once.
    bool step(const Moment& now, double step_s);

private:
    void add(LogEntry entry);

    Logbook* logbook_;
    std::string airport_;
    bool sortie_counted_ = false;
    bool landing_written_ = false; ///< The newest entry is the present landing, which may still bounce.
    bool crash_written_ = false;
    int best_before_ = 0; ///< The best score without the present landing.
    double airborne_s_ = 0.0;
};

} // namespace circuit::game

#include "game/logbook.h"

#include "engine/core/file.h"
#include "engine/core/key_value_file.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <sstream>
#include <utility>

namespace circuit::game {
namespace {

constexpr double kQ1Score = 600.0;
constexpr double kQ2Score = 350.0;
/// As in Flight: shorter hops are bounces.
constexpr double kBounceS = 3.0;

constexpr std::array<PilotLevel, 5> kLevels{{{"STUDENT PILOT", 0, 0, 0.0},
                                             {"WINGMAN", 5, 3, 0.5},
                                             {"FLIGHT LEAD", 20, 12, 4.0},
                                             {"INSTRUCTOR PILOT", 50, 35, 12.0},
                                             {"WEAPONS OFFICER", 100, 75, 30.0}}};

bool reached(const Logbook& logbook, const PilotLevel& level) {
    return logbook.sorties >= level.sorties && logbook.landings >= level.landings &&
           logbook.airborne_s >= level.hours * 3600.0;
}

std::size_t level_index(const Logbook& logbook) {
    std::size_t index = 0;
    while (index + 1 < kLevels.size() && reached(logbook, kLevels.at(index + 1))) {
        ++index;
    }
    return index;
}

} // namespace

core::Result<Logbook> load_logbook(const std::filesystem::path& path) {
    Logbook logbook;
    if (!std::filesystem::exists(path)) {
        return logbook;
    }
    const auto file = core::KeyValueFile::load(path);
    if (!file) {
        return file.error();
    }
    const auto callsign = file.value().text("callsign");
    if (!callsign) {
        return callsign.error();
    }
    logbook.callsign = callsign.value();
    const auto damaged = [&path](std::string_view key) {
        return core::Error{std::format("{}: {} is not what Circuit writes", core::to_utf8(path), key)};
    };
    for (const auto& [key, target] :
         {std::pair{"sorties", &logbook.sorties}, std::pair{"landings", &logbook.landings},
          std::pair{"crashes", &logbook.crashes}, std::pair{"best_score", &logbook.best_score}}) {
        const auto number = file.value().number(key);
        if (!number) {
            return number.error();
        }
        if (!(number.value() >= 0.0 && number.value() <= 1e9)) {
            return damaged(key);
        }
        *target = static_cast<int>(number.value());
    }
    const auto airborne = file.value().number("airborne_s");
    if (!airborne) {
        return airborne.error();
    }
    if (!(airborne.value() >= 0.0)) {
        return damaged("airborne_s");
    }
    logbook.airborne_s = airborne.value();
    for (std::size_t i = 1; i <= Logbook::kRecent; ++i) {
        const std::string key = std::format("recent.{}", i);
        if (!file.value().contains(key)) {
            break;
        }
        std::istringstream words(file.value().text(key).value());
        LogEntry entry;
        std::string end;
        words >> entry.airport >> end;
        entry.crashed = end == "crash";
        if (!entry.crashed) {
            words >> entry.sink_m_s >> entry.centreline_offset_m >> entry.score;
            // On a ship, the wire follows.
            if (!words.fail() && !words.eof()) {
                std::string name;
                int wire = 0;
                words >> name >> wire;
                if (name != "wire") {
                    return damaged(key);
                }
                entry.wire = wire;
            }
        }
        if (words.fail() || (!entry.crashed && end != "landing")) {
            return damaged(key);
        }
        logbook.recent.push_back(std::move(entry));
    }
    return logbook;
}

core::Result<void> save_logbook(const Logbook& logbook, const std::filesystem::path& path) {
    std::string text = std::format(R"(# Circuit logbook. Delete this file to start again as a new pilot.
callsign = {}
sorties = {}
landings = {}
crashes = {}
best_score = {}
airborne_s = {:.1f}
# airport, landing or crash, sink in m/s, metres from the centreline, points, on a ship the wire or 0; the newest last
)",
                                   logbook.callsign, logbook.sorties, logbook.landings, logbook.crashes,
                                   logbook.best_score, logbook.airborne_s);
    for (std::size_t i = 0; i < logbook.recent.size(); ++i) {
        const LogEntry& entry = logbook.recent[i];
        text += entry.crashed ? std::format("recent.{} = {} crash\n", i + 1, entry.airport)
                              : std::format("recent.{} = {} landing {} {} {}{}\n", i + 1, entry.airport,
                                            entry.sink_m_s, entry.centreline_offset_m, entry.score,
                                            entry.wire ? std::format(" wire {}", *entry.wire) : "");
    }
    return core::replace_file(path, text);
}

std::optional<double> mean_score(const Logbook& logbook) {
    if (logbook.recent.empty()) {
        return std::nullopt;
    }
    double sum = 0.0;
    for (const LogEntry& entry : logbook.recent) {
        sum += entry.score;
    }
    return sum / static_cast<double>(logbook.recent.size());
}

Qualification qualification(const Logbook& logbook) {
    const auto mean = mean_score(logbook);
    if (!mean) {
        return Qualification::kNotEvaluated;
    }
    return *mean >= kQ1Score   ? Qualification::kQ1
           : *mean >= kQ2Score ? Qualification::kQ2
                               : Qualification::kQ3;
}

std::string_view name_of(Qualification qualification) {
    switch (qualification) {
    case Qualification::kQ1:
        return "Q-1";
    case Qualification::kQ2:
        return "Q-2";
    case Qualification::kQ3:
        return "Q-3";
    case Qualification::kNotEvaluated:
        break;
    }
    return "N/E";
}

std::string_view meaning_of(Qualification qualification) {
    switch (qualification) {
    case Qualification::kQ1:
        return "QUALIFIED";
    case Qualification::kQ2:
        return "QUALIFIED, MORE TRAINING NEEDED";
    case Qualification::kQ3:
        return "UNQUALIFIED";
    case Qualification::kNotEvaluated:
        break;
    }
    return "NOT EVALUATED, LAND ONCE";
}

const PilotLevel& pilot_level(const Logbook& logbook) {
    return kLevels.at(level_index(logbook));
}

const PilotLevel* next_level(const Logbook& logbook) {
    const std::size_t next = level_index(logbook) + 1;
    return next < kLevels.size() ? &kLevels.at(next) : nullptr;
}

LogbookKeeper::LogbookKeeper(Logbook& logbook, std::string airport)
    : logbook_(&logbook), airport_(std::move(airport)) {}

void LogbookKeeper::add(LogEntry entry) {
    if (logbook_->recent.size() == Logbook::kRecent) {
        logbook_->recent.erase(logbook_->recent.begin());
    }
    logbook_->recent.push_back(std::move(entry));
}

bool LogbookKeeper::step(const Moment& now, double step_s) {
    if (now.crashed) {
        if (crash_written_) {
            return false;
        }
        crash_written_ = true;
        ++logbook_->crashes;
        add({airport_, true, 0.0, 0.0, 0});
        return true;
    }
    crash_written_ = false;
    if (!now.has_flown) {
        sortie_counted_ = false; // Before the first takeoff, or started again.
    } else if (!sortie_counted_) {
        sortie_counted_ = true;
        ++logbook_->sorties;
    }
    if (!now.on_ground) {
        logbook_->airborne_s += step_s;
        airborne_s_ += step_s;
        landing_written_ = landing_written_ && airborne_s_ <= kBounceS;
        return false;
    }
    airborne_s_ = 0.0;
    if (!now.landing) {
        landing_written_ = false;
        return false;
    }
    const Landing& landing = *now.landing;
    const LogEntry entry{landing.on_deck ? std::string(kShip) : airport_,
                         false,
                         landing.sink_m_s,
                         landing.centreline_offset_m,
                         landing.score,
                         landing.on_deck ? std::optional(landing.wire) : std::nullopt};
    if (landing_written_ && !logbook_->recent.empty()) {
        if (logbook_->recent.back() == entry) {
            return false;
        }
        logbook_->recent.back() = entry; // It bounced, or a wire caught the hook.
    } else {
        landing_written_ = true;
        best_before_ = logbook_->best_score;
        ++logbook_->landings;
        add(entry);
    }
    logbook_->best_score = std::max(best_before_, entry.score);
    return true;
}

} // namespace circuit::game

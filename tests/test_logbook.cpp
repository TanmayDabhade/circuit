#include "game/logbook.h"

#include <catch_amalgamated.hpp>
#include <filesystem>
#include <fstream>
#include <string>

using namespace circuit;
using game::Landing;
using game::Logbook;
using game::LogbookKeeper;
using game::Qualification;

namespace {

/// A file that goes away with the test.
struct TemporaryFile {
    explicit TemporaryFile(const std::string& name) : path(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove(path);
    }
    ~TemporaryFile() {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }
    TemporaryFile(const TemporaryFile&) = delete;
    TemporaryFile& operator=(const TemporaryFile&) = delete;
    std::filesystem::path path;
};

void repeat(LogbookKeeper& keeper, const LogbookKeeper::Moment& moment, double seconds) {
    for (int i = 0; i < static_cast<int>(seconds * 4.0); ++i) {
        keeper.step(moment, 0.25);
    }
}

} // namespace

TEST_CASE("A circuit is one sortie and one landing, however often it bounces", "[logbook]") {
    Logbook book;
    LogbookKeeper keeper(book, "BSTR");
    repeat(keeper, {true, false, false, {}}, 10.0);
    CHECK(book == Logbook{});
    repeat(keeper, {false, false, false, {}}, 4.0);
    repeat(keeper, {false, true, false, {}}, 56.0);
    CHECK(book.sorties == 1);
    CHECK(book.airborne_s == 60.0);
    CHECK(keeper.step({true, true, false, Landing{1.0, 4.0, 800}}, 0.25));
    CHECK_FALSE(keeper.step({true, true, false, Landing{1.0, 4.0, 800}}, 0.25));
    repeat(keeper, {false, true, false, Landing{1.0, 4.0, 800}}, 1.0);
    CHECK(keeper.step({true, true, false, Landing{2.0, 4.0, 600}}, 0.25)); // Harder the second time.
    CHECK(book.landings == 1);
    REQUIRE(book.recent.size() == 1);
    CHECK(book.recent[0] == game::LogEntry{"BSTR", false, 2.0, 4.0, 600});
    // Touch and go: another landing of the same sortie.
    repeat(keeper, {false, true, false, Landing{2.0, 4.0, 600}}, 30.0);
    keeper.step({true, true, false, Landing{0.5, 1.0, 950}}, 0.25);
    CHECK(book.landings == 2);
    CHECK(book.sorties == 1);
    CHECK(book.best_score == 950);
    // Started again.
    repeat(keeper, {true, false, false, {}}, 2.0);
    repeat(keeper, {false, true, false, {}}, 5.0);
    CHECK(book.sorties == 2);
}

TEST_CASE("A crash is written once and counts as a landing without points", "[logbook]") {
    Logbook book;
    LogbookKeeper keeper(book, "BHAL");
    repeat(keeper, {false, true, false, {}}, 10.0);
    CHECK(keeper.step({true, true, true, {}}, 0.25));
    repeat(keeper, {true, true, true, {}}, 10.0);
    CHECK(book.crashes == 1);
    CHECK(book.landings == 0);
    CHECK(book.recent.size() == 1);
    CHECK(game::qualification(book) == Qualification::kQ3);
    repeat(keeper, {true, false, false, {}}, 1.0);
    CHECK(keeper.step({true, true, true, {}}, 0.25)); // The next attempt.
    CHECK(book.crashes == 2);
}

TEST_CASE("Only the last landings make the grade", "[logbook]") {
    Logbook book;
    CHECK(game::qualification(book) == Qualification::kNotEvaluated);
    LogbookKeeper keeper(book, "BHAL");
    const auto land = [&](int score) {
        repeat(keeper, {false, true, false, {}}, 10.0);
        keeper.step({true, true, false, Landing{1.0, 0.0, score}}, 0.25);
    };
    for (std::size_t i = 0; i < Logbook::kRecent; ++i) {
        land(100);
    }
    CHECK(game::qualification(book) == Qualification::kQ3);
    for (std::size_t i = 0; i < Logbook::kRecent / 2; ++i) {
        land(900);
    }
    CHECK(book.recent.size() == Logbook::kRecent);
    CHECK(game::mean_score(book).value_or(0.0) == 500.0);
    CHECK(game::qualification(book) == Qualification::kQ2);
    for (std::size_t i = 0; i < Logbook::kRecent / 2; ++i) {
        land(900);
    }
    CHECK(game::qualification(book) == Qualification::kQ1);
}

TEST_CASE("A trap is written with its wire once the hook has caught it", "[logbook][carrier]") {
    Logbook book;
    LogbookKeeper keeper(book, "BSTR");
    repeat(keeper, {false, true, false, {}}, 10.0);
    keeper.step({true, true, false, Landing{3.5, 0.5, 500, true, 0}}, 0.25); // The wheels are down first.
    CHECK(book.best_score == 500);
    CHECK(keeper.step({true, true, false, Landing{3.5, 0.5, 400, true, 1}}, 0.25));
    REQUIRE(book.recent.size() == 1);
    CHECK(book.recent[0] == game::LogEntry{"CVN", false, 3.5, 0.5, 400, 1});
    CHECK(book.best_score == 400); // Not the points of what it was not.
    CHECK(book.landings == 1);
}

TEST_CASE("Levels need sorties, landings and time together", "[logbook]") {
    Logbook book;
    const std::string_view first = game::pilot_level(book).name;
    const game::PilotLevel next = *game::next_level(book);
    book.sorties = next.sorties;
    book.landings = next.landings;
    CHECK(game::pilot_level(book).name == first);
    book.airborne_s = next.hours * 3600.0;
    CHECK(game::pilot_level(book).name == next.name);
    book.sorties = book.landings = 100'000;
    book.airborne_s = 1e9;
    CHECK(game::next_level(book) == nullptr);
}

TEST_CASE("The logbook survives a restart of the game", "[logbook]") {
    const TemporaryFile file("circuit-test-logbook.cfg");
    CHECK(game::load_logbook(file.path).value() == Logbook{});
    Logbook book;
    book.callsign = "COBRA 1";
    book.sorties = 12;
    book.landings = 9;
    book.crashes = 2;
    book.airborne_s = 5400.5;
    book.best_score = 877;
    book.recent = {{"BSTR", false, 2.59, -13.25, 424},
                   {"RZUB", true, 0.0, 0.0, 0},
                   {"CVN", false, 3.5, 0.5, 1000, 3},
                   {"CVN", false, 3.5, 0.5, 500, 0}};
    REQUIRE(game::save_logbook(book, file.path));
    CHECK(game::load_logbook(file.path).value() == book);
}

TEST_CASE("A damaged logbook is an error that names the line", "[logbook]") {
    const TemporaryFile file("circuit-test-damaged-logbook.cfg");
    const std::string good =
        "callsign = VIPER 1\nsorties = 1\nlandings = 1\ncrashes = 0\nbest_score = 5\nairborne_s = 9\n";
    for (const auto& [text, key] :
         {std::pair{good + "recent.1 = BSTR landing two 3 4\n", "recent.1"},
          std::pair{good + "recent.1 = BSTR\n", "recent.1"},
          std::pair{good + "recent.1 = CVN landing 2 3 4 wire\n", "recent.1"},
          std::pair{good + "recent.1 = CVN landing 2 3 4 wires 2\n", "recent.1"},
          std::pair{std::string("callsign = VIPER 1\nsorties = -4\n"), "sorties"}}) {
        std::ofstream(file.path, std::ios::trunc) << text;
        const auto loaded = game::load_logbook(file.path);
        REQUIRE_FALSE(loaded);
        CHECK(loaded.error().message.find(key) != std::string::npos);
    }
}

#include "game/callouts.h"
#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <vector>

namespace {
using namespace circuit::game;
TEST_CASE("Spoken clearances, lock tones and terrain alerts mix at game volume", "[sound]") {
    Callouts calls;
    REQUIRE(calls.load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/audio"));
    const auto hear = [&] {
        std::vector<float> samples(48000);
        calls.mix(samples);
        REQUIRE(std::ranges::all_of(samples, [](float v) { return std::abs(v) <= 1.F; }));
        return samples;
    };
    const auto audible = [](const auto& samples) {
        return std::ranges::any_of(samples, [](float v) { return std::abs(v) > .02F; });
    };
    calls.update(1, false, false, false);
    CHECK_FALSE(audible(hear()));
    for (auto clearance : {Clearance::kTaxiToRunway, Clearance::kHoldPosition, Clearance::kTakeoff,
                           Clearance::kLand, Clearance::kExpectGoAround, Clearance::kTaxiToStand}) {
        calls.tower(clearance);
        CHECK(audible(hear()));
    }
    calls.update(0, false, false, false);
    CHECK_FALSE(audible(hear()));
    calls.update(1, true, false, false);
    const auto tone = hear();
    CHECK(audible(tone));
    CHECK(audible(hear()));
    calls.update(1, true, true, false);
    const auto lock = hear();
    CHECK(audible(lock));
    CHECK_FALSE(tone == lock);
    calls.update(1, true, true, true);
    const auto warning = hear();
    CHECK(audible(warning));
    calls.update(1, false, false, false);
    CHECK_FALSE(audible(hear()));
    calls.tower(Clearance::kTakeoff);
    calls.update(1, false, false, true);
    CHECK(hear() == warning);
    calls.update(0, true, true, true);
    CHECK_FALSE(audible(hear()));
}
} // namespace

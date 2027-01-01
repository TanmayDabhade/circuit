#include "engine/core/file.h"
#include "engine/core/sha256.h"
#include "game/detail_level.h"

#include <catch_amalgamated.hpp>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <string>
#include <vector>

using namespace circuit;
using game::DetailLevel;

TEST_CASE("The aircraft gets coarser as it shrinks and finer as it grows", "[game][detail]") {
    DetailLevel detail(3);
    CHECK(detail.update(1000.0) == 0);
    CHECK(detail.update(401.0) == 0);
    CHECK(detail.update(399.0) == 1);
    CHECK(detail.update(151.0) == 1);
    CHECK(detail.update(149.0) == 2);
    CHECK(detail.update(0.0) == 2);
    CHECK(detail.update(181.0) == 1);
    CHECK(detail.update(481.0) == 0);
    // Inside the model, and after a jump to another camera.
    CHECK(detail.update(10.0) == 2);
    CHECK(detail.update(std::numeric_limits<double>::infinity()) == 0);
    CHECK(DetailLevel(1).update(1.0) == 0);
}

TEST_CASE("A size that wavers around a limit switches the level once", "[game][detail]") {
    for (const double limit_px : {150.0, 400.0}) {
        DetailLevel detail(3);
        std::size_t level = detail.update(limit_px * 1.15);
        int switches = 0;
        for (int frame = 0; frame < 1000; ++frame) {
            const std::size_t now = detail.update(limit_px * (frame % 2 == 0 ? 0.9 : 1.15));
            switches += now != level ? 1 : 0;
            level = now;
        }
        CHECK(switches == 1);
    }
}

TEST_CASE("Every level of the F-16C has the parts that move, and the corrected lettering", "[game][detail]") {
    const std::filesystem::path folder = CIRCUIT_SOURCE_DIR "/assets/aircraft/f16c";
    const std::vector<std::filesystem::path> files = game::detail_files(folder / "f16c_lod0.glb");
    REQUIRE(files ==
            std::vector{folder / "f16c_lod0.glb", folder / "f16c_lod1.glb", folder / "f16c_lod2.glb"});
    const auto document = core::read_file(CIRCUIT_SOURCE_DIR "/docs/engineering/ASSET_PIPELINE.md").value();
    for (const auto& file : files) {
        CAPTURE(file);
        const auto bytes = core::read_file(file).value();
        const std::string model(bytes.begin(), bytes.end());
        for (const char* name : {"\"Rudder\"", "\"Stabilator_L\"", "\"Flaperon_R\"", "\"Leading_Flap_L\"",
                                 "\"Gear_Nose\"", "\"Wheel_Main_R\"", "\"Tail_BaseColor_Right\""}) {
            CHECK_THAT(model, Catch::Matchers::ContainsSubstring(name));
        }
        CHECK_THAT(std::string(document.begin(), document.end()),
                   Catch::Matchers::ContainsSubstring(core::sha256_hex(bytes)));
    }
    CHECK(game::detail_files("glider.glb") == std::vector<std::filesystem::path>{"glider.glb"});
}

TEST_CASE("No pylon of the F-16C stands in front of its wing", "[game][detail]") {
    // File axes: x to the rear, y up, z sideways, in metres. The leading edge runs from (-0.22, 1.32) to
    // (2.717, 4.82) in x and z, measured from f16c_lod0.glb. The pylons once began 0.40 m ahead of it. The
    // edge of the flap itself lies up to 0.08 m ahead of that line, so 0.10 m is the limit.
    constexpr double kAheadM = 0.10;
    for (const int level : {0, 1, 2}) {
        CAPTURE(level);
        const std::filesystem::path folder = CIRCUIT_SOURCE_DIR "/assets/aircraft/f16c";
        const auto bytes = core::read_file(folder / ("f16c_lod" + std::to_string(level) + ".glb")).value();
        std::uint32_t text_size = 0;
        REQUIRE(bytes.size() > 28);
        std::memcpy(&text_size, bytes.data() + 12, sizeof text_size);
        const std::size_t start = std::size_t{28} + text_size;
        REQUIRE(bytes.size() > start);
        std::vector<float> numbers((bytes.size() - start) / sizeof(float));
        std::memcpy(numbers.data(), bytes.data() + start, numbers.size() * sizeof(float));
        int ahead = 0;
        int on_the_wing = 0;
        for (std::size_t i = 0; i + 2 < numbers.size(); ++i) {
            const double x = numbers[i];
            const double y = numbers[i + 1];
            const double z = std::abs(static_cast<double>(numbers[i + 2]));
            for (const double pylon_m : {2.62, 3.72}) {
                if (!(std::abs(z - pylon_m) < 0.08 && y > 1.55 && y < 1.85)) {
                    continue;
                }
                const double edge = -0.22 + (pylon_m - 1.32) * (2.717 + 0.22) / 3.5;
                ahead += x > edge - 0.45 && x < edge - kAheadM ? 1 : 0;
                on_the_wing += x >= edge && x < edge + 0.95 ? 1 : 0;
            }
        }
        CHECK(ahead == 0);
        CHECK(on_the_wing > 100); // The search does find the wing and its pylons.
    }
}

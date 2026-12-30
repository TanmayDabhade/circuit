#include "engine/core/file.h"
#include "engine/core/sha256.h"
#include "game/detail_level.h"

#include <catch_amalgamated.hpp>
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

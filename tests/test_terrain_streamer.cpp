#include "world/terrain_streamer.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <set>
#include <thread>

using namespace circuit;
using world::TerrainStreamer;
using world::TileKey;

namespace {

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction loaded =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    return loaded;
}

/// Plays the renderer's part and checks every promise on the way.
class Picture {
public:
    void apply(const world::TerrainChanges& changes, const TerrainStreamer& streamer) {
        for (const world::LoadedTile& added : changes.added) {
            REQUIRE(tiles_.insert(added.key).second);
            REQUIRE_FALSE(added.tile.mesh.indices.empty());
        }
        for (const TileKey& key : changes.removed) {
            REQUIRE(tiles_.erase(key) == 1);
        }
        REQUIRE(tiles_.size() == streamer.loaded_count());
        double area = 0.0;
        for (const TileKey& key : streamer.visible()) {
            REQUIRE(tiles_.contains(key));
            area += std::exp2(-2 * key.level);
        }
        REQUIRE((area == 2.0 || (area == 0.0 && !started_))); // The whole Earth, once.
        started_ = area > 0.0;
    }

private:
    std::set<TileKey> tiles_;
    bool started_ = false;
};

simulation::GeodeticPosition over(double x_km, double y_km, double height_m) {
    return world::geodetic_from_map({x_km, y_km}, height_m);
}

/// Repeats update() until everything is there. Fails after a time that only a hang could take.
int settle(TerrainStreamer& streamer, Picture& picture, const simulation::GeodeticPosition& camera) {
    const auto give_up = std::chrono::steady_clock::now() + std::chrono::seconds(100);
    int updates = 0;
    do {
        const auto changes = streamer.update(camera);
        REQUIRE(changes.added.size() <= TerrainStreamer::kAddedPerUpdate);
        picture.apply(changes, streamer);
        ++updates;
        if (changes.added.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        REQUIRE(std::chrono::steady_clock::now() < give_up);
    } while (!streamer.complete());
    return updates;
}

} // namespace

TEST_CASE("Terrain arrives piece by piece without a hole", "[world][terrain][threads]") {
    TerrainStreamer streamer(terrain(), 2);
    Picture picture;
    settle(streamer, picture, over(250.0, 440.0, 50'000.0));
    world::TileSelection expected(terrain());
    expected.update(over(250.0, 440.0, 50'000.0));
    CHECK(std::ranges::is_permutation(streamer.visible(), expected.tiles()));

    // Down, and over to other ground, while tiles for the last place are still on their way.
    for (double x_km = 250.0; x_km < 290.0; x_km += 1.0) {
        picture.apply(streamer.update(over(x_km, 440.0, 12'000.0)), streamer);
    }
    settle(streamer, picture, over(290.0, 440.0, 12'000.0));
    CHECK(streamer.update(over(290.0, 440.0, 12'000.0)).added.empty()); // Settled means settled.
}

TEST_CASE("Loading everything gives the same tiles every time", "[world][terrain][threads]") {
    const auto camera = over(60.0, 420.0, 20'000.0);
    for (const unsigned workers : {1U, 3U}) {
        TerrainStreamer streamer(terrain(), workers);
        Picture picture;
        picture.apply(streamer.load_all(camera), streamer);
        CHECK(streamer.complete());
        world::TileSelection expected(terrain());
        expected.update(camera);
        CHECK(std::ranges::is_permutation(streamer.visible(), expected.tiles()));
        CHECK(streamer.load_all(camera).added.empty());
    }
}

TEST_CASE("Tiles that are no longer needed go, the oldest first", "[world][terrain][threads]") {
    constexpr std::size_t kRoom = 600;
    TerrainStreamer streamer(terrain(), 3, kRoom);
    Picture picture;
    const auto visit = [&](double x_km) {
        const auto changes = streamer.load_all(over(x_km, 420.0, 30'000.0));
        picture.apply(changes, streamer);
        CHECK(streamer.loaded_count() <= kRoom);
        return changes.added.size();
    };
    // Each place needs about 530 tiles and shares the coarse and distant ones with the others.
    for (const double x_km : {60.0, 220.0, 800.0}) {
        CHECK(visit(x_km) > 50);
    }
    CHECK(streamer.loaded_count() == kRoom);
    CHECK(visit(800.0) == 0);
    CHECK(visit(60.0) > 50); // Forgotten since.
}

TEST_CASE("Stopping does not wait for unfinished terrain", "[world][terrain][threads]") {
    for (int i = 0; i < 20; ++i) {
        TerrainStreamer streamer(terrain(), 3);
        TerrainStreamer moved(std::move(streamer));
        static_cast<void>(moved.update(over(60.0, 420.0 + i, 100.0)));
    }
    SUCCEED("All workers joined");
}

#pragma once

#include "world/terrain_tiles.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <vector>

namespace circuit::world {

struct LoadedTile {
    TileKey key;
    TerrainTile tile;
};

/// What the picture has to change after an update.
struct TerrainChanges {
    std::vector<LoadedTile> added;
    std::vector<TileKey> removed;
};

/// Keeps the tiles around the camera ready, built by worker threads (docs/decisions/0007-terrain-threads.md).
/// A tile stays visible until everything that replaces it is there, so the ground never has a hole.
class TerrainStreamer {
public:
    /// More than these in one frame would show as a stutter.
    static constexpr std::size_t kAddedPerUpdate = 3;
    /// Tiles kept, unless more are needed at once: seen before and likely to be seen again.
    static constexpr std::size_t kCapacity = 900;

    /// `terrain` must outlive the streamer. `workers` 0 chooses by the machine.
    explicit TerrainStreamer(const TerrainFunction& terrain, unsigned workers = 0,
                             std::size_t capacity = kCapacity);
    TerrainStreamer(TerrainStreamer&&) noexcept;
    TerrainStreamer& operator=(TerrainStreamer&&) noexcept;
    TerrainStreamer(const TerrainStreamer&) = delete;
    TerrainStreamer& operator=(const TerrainStreamer&) = delete;
    ~TerrainStreamer(); ///< Waits for the workers, each at most for the tile it is on.

    /// Once per frame. Never waits for a tile.
    [[nodiscard]] TerrainChanges update(const simulation::GeodeticPosition& camera);

    /// Waits until everything for this camera is there: before the first frame, and off screen.
    [[nodiscard]] TerrainChanges load_all(const simulation::GeodeticPosition& camera);

    /// Tiles to draw now. All of them were added and not removed. Empty until the coarsest have arrived.
    std::span<const TileKey> visible() const { return visible_; }
    /// Whether visible() is all that was wanted.
    bool complete() const { return complete_; }
    std::size_t loaded_count() const { return last_needed_.size(); }

private:
    class Workers;

    void select(const simulation::GeodeticPosition& camera);
    void accept(std::vector<LoadedTile> finished, TerrainChanges& changes);
    void remove_unused(TerrainChanges& changes);
    bool cover(const TileKey& key, std::vector<TileKey>& tiles) const;

    TileSelection selection_;
    std::size_t capacity_;
    std::vector<TileKey> needed_; ///< Chosen tiles and all above them, coarsest first, then nearest first.
    std::map<TileKey, std::uint64_t> last_needed_; ///< Loaded tiles, with the update that last needed them.
    std::vector<TileKey> visible_;
    std::uint64_t updates_ = 0;
    bool complete_ = false;
    std::unique_ptr<Workers> workers_;
};

} // namespace circuit::world

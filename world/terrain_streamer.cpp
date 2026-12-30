#include "world/terrain_streamer.h"

#include <algorithm>
#include <condition_variable>
#include <iterator>
#include <limits>
#include <mutex>
#include <set>
#include <thread>
#include <utility>

namespace circuit::world {

/// The only code that runs on other threads. Everything mutable is guarded by `mutex_`.
class TerrainStreamer::Workers {
public:
    Workers(const TerrainFunction& terrain, unsigned count) : terrain_(&terrain) {
        threads_.reserve(count);
        for (unsigned i = 0; i < count; ++i) {
            threads_.emplace_back([this] { run(); });
        }
    }
    Workers(const Workers&) = delete;
    Workers& operator=(const Workers&) = delete;
    ~Workers() {
        {
            const std::scoped_lock lock(mutex_);
            stop_ = true;
        }
        work_.notify_all();
        for (std::thread& thread : threads_) {
            thread.join();
        }
    }

    /// Replaces what is waiting to be built; the first is built first. Tiles in progress are still delivered.
    void want(std::vector<TileKey> keys) {
        std::ranges::reverse(keys); // Taken from the back.
        {
            const std::scoped_lock lock(mutex_);
            waiting_.swap(keys);
        }
        work_.notify_all();
    }

    /// Up to `limit` finished tiles, oldest first. With `wait`, at least one, if any is waiting or in
    /// progress.
    std::vector<LoadedTile> take(std::size_t limit, bool wait) {
        std::unique_lock lock(mutex_);
        if (wait) {
            done_.wait(lock,
                       [this] { return !finished_.empty() || (waiting_.empty() && building_.empty()); });
        }
        const std::size_t count = std::min(limit, finished_.size());
        const auto end = finished_.begin() + static_cast<std::ptrdiff_t>(count);
        std::vector<LoadedTile> taken(std::make_move_iterator(finished_.begin()),
                                      std::make_move_iterator(end));
        finished_.erase(finished_.begin(), end);
        return taken;
    }

private:
    void run() {
        std::unique_lock lock(mutex_);
        while (true) {
            work_.wait(lock, [this] { return stop_ || !waiting_.empty(); });
            if (stop_) {
                return;
            }
            const TileKey key = waiting_.back();
            waiting_.pop_back();
            // The main thread asks again for what it has not received yet.
            if (building_.contains(key) ||
                std::ranges::find(finished_, key, &LoadedTile::key) != finished_.end()) {
                if (waiting_.empty()) {
                    done_.notify_all();
                }
                continue;
            }
            building_.insert(key);
            lock.unlock();
            LoadedTile built{key, build_tile(*terrain_, key)};
            lock.lock();
            building_.erase(key);
            finished_.push_back(std::move(built));
            done_.notify_all();
        }
    }

    const TerrainFunction* terrain_;
    std::mutex mutex_;
    std::condition_variable work_; ///< Something to build, or stop.
    std::condition_variable done_; ///< Something finished, or nothing left to do.
    std::vector<TileKey> waiting_;
    std::set<TileKey> building_;
    std::vector<LoadedTile> finished_;
    bool stop_ = false;
    std::vector<std::thread> threads_; ///< Last, so it starts when the rest is ready.
};

TerrainStreamer::TerrainStreamer(const TerrainFunction& terrain, unsigned workers, std::size_t capacity)
    : selection_(terrain), capacity_(capacity),
      workers_(std::make_unique<Workers>(
          terrain, workers > 0 ? workers : std::clamp(std::thread::hardware_concurrency(), 3U, 5U) - 2U)) {}

TerrainStreamer::TerrainStreamer(TerrainStreamer&&) noexcept = default;
TerrainStreamer& TerrainStreamer::operator=(TerrainStreamer&&) noexcept = default;
TerrainStreamer::~TerrainStreamer() = default;

TerrainChanges TerrainStreamer::update(const simulation::GeodeticPosition& camera) {
    TerrainChanges changes;
    select(camera);
    accept(workers_->take(kAddedPerUpdate, false), changes);
    remove_unused(changes);
    return changes;
}

TerrainChanges TerrainStreamer::load_all(const simulation::GeodeticPosition& camera) {
    TerrainChanges changes;
    select(camera);
    accept({}, changes); // complete_ still speaks of the last camera.
    while (!complete_) {
        accept(workers_->take(std::numeric_limits<std::size_t>::max(), true), changes);
    }
    remove_unused(changes);
    return changes;
}

void TerrainStreamer::select(const simulation::GeodeticPosition& camera) {
    ++updates_;
    selection_.update(camera);
    // Tiles above the chosen ones are kept too: they stand in for what has not arrived.
    needed_.assign(selection_.split().begin(), selection_.split().end());
    needed_.insert(needed_.end(), selection_.tiles().begin(), selection_.tiles().end());
    const glm::dvec3 camera_ecef_m = simulation::ecef_from_geodetic(camera);
    std::vector<std::pair<double, TileKey>> missing;
    for (const TileKey& key : needed_) {
        if (const auto loaded = last_needed_.find(key); loaded != last_needed_.end()) {
            loaded->second = updates_;
        } else {
            missing.emplace_back(tile_distance_m(key, camera, camera_ecef_m), key);
        }
    }
    std::ranges::sort(missing, [](const auto& a, const auto& b) {
        return std::pair(a.second.level, a.first) < std::pair(b.second.level, b.first);
    });
    std::vector<TileKey> wanted;
    wanted.reserve(missing.size());
    for (const auto& [distance, key] : missing) {
        wanted.push_back(key);
    }
    workers_->want(std::move(wanted));
}

void TerrainStreamer::accept(std::vector<LoadedTile> finished, TerrainChanges& changes) {
    for (LoadedTile& tile : finished) {
        // Between two updates a tile can be delivered and asked for again.
        if (last_needed_.try_emplace(tile.key, updates_).second) {
            changes.added.push_back(std::move(tile));
        }
    }
    std::vector<TileKey> tiles;
    const std::size_t wanted = selection_.tiles().size();
    if (cover({0, 0, 0}, tiles) && cover({0, 1, 0}, tiles)) {
        complete_ = tiles.size() == wanted && std::ranges::all_of(tiles, [this](const TileKey& key) {
                        return !selection_.split().contains(key);
                    });
        visible_ = std::move(tiles);
    }
}

bool TerrainStreamer::cover(const TileKey& key, std::vector<TileKey>& tiles) const {
    if (selection_.split().contains(key)) {
        const std::size_t before = tiles.size();
        const auto children = key.children();
        if (std::ranges::all_of(children, [&](const TileKey& child) { return cover(child, tiles); })) {
            return true;
        }
        tiles.resize(before);
    }
    if (!last_needed_.contains(key)) {
        return false;
    }
    tiles.push_back(key);
    return true;
}

void TerrainStreamer::remove_unused(TerrainChanges& changes) {
    if (last_needed_.size() <= capacity_) {
        return;
    }
    std::vector<std::pair<std::uint64_t, TileKey>> unused;
    for (const auto& [key, update] : last_needed_) {
        if (update != updates_) {
            unused.emplace_back(update, key);
        }
    }
    std::ranges::sort(unused);
    const std::size_t count = std::min(unused.size(), last_needed_.size() - capacity_);
    for (std::size_t i = 0; i < count; ++i) {
        const TileKey key = unused[i].second;
        last_needed_.erase(key);
        // Added and removed in one update: nobody needs to hear of it.
        if (std::erase_if(changes.added, [&](const LoadedTile& tile) { return tile.key == key; }) == 0) {
            changes.removed.push_back(key);
        }
    }
}

} // namespace circuit::world

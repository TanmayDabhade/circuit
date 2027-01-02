#pragma once
#include "engine/core/result.h"
#include "game/tower.h"
#include <array>
#include <atomic>
#include <filesystem>
#include <span>
#include <vector>

namespace circuit::game {
/// Main thread loads speech before opening the device. Only mix() runs on the audio thread.
class Callouts {
public:
    core::Result<void> load(const std::filesystem::path& directory);
    void tower(Clearance clearance);
    void bombs_away() { dropped_.store(true); }
    void update(double volume, bool tone, bool tracked, bool pull_up);
    void mix(std::span<float> samples) noexcept;

private:
    enum Voice { kPullUp, kLock, kTone, kTaxi, kHold, kTakeoff, kLand, kTraffic, kStand, kDrop, kNone };
    std::array<std::vector<float>, kNone> clips_{};
    std::atomic<bool> dropped_{false};
    std::atomic<Voice> radio_{kNone};
    std::atomic<float> volume_{0};
    std::atomic<bool> tone_{false}, tracked_{false}, pull_up_{false};
    Voice playing_ = kNone;
    std::size_t cursor_ = 0;
    bool had_tone_ = false, was_tracked_ = false;
    int pulse_ = 0;
};
} // namespace circuit::game

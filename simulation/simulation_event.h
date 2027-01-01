#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace circuit::simulation {

enum class SimulationEventKind {
    kSurfaceContact, ///< The wheels or airframe met the ground. `value` is the closing speed in m/s,
                     ///< positive.
    kLiftoff,        ///< Last wheel left contact this tick.
    kGearDownLocked,
    kGearUpLocked,
    kCableCaught,   ///< The hook caught an arresting cable. `value` is the speed in m/s.
    kCatapultFired, ///< The stroke begins. `value` is the speed over the deck it will end with, in m/s.
    kCatapultLetGo, ///< The stroke is over. `value` is the speed over the deck in m/s.
};

/// Something that happened during a step, in physical terms. Whether a contact is a landing or a crash is a
/// game rule and is decided outside the simulation.
struct SimulationEvent {
    SimulationEventKind kind{};
    std::uint64_t tick = 0; ///< The step that produced it; equals the clock after that step.
    double value = 0.0;
};

/// Events of one step in the order they happened. Fixed capacity, so a step never allocates.
class SimulationEventBuffer {
public:
    static constexpr std::size_t kCapacity = 16;

    /// Returns false when full. Overflow is counted rather than ignored.
    bool push(const SimulationEvent& event) {
        if (count_ == kCapacity) {
            ++overflowed_;
            return false;
        }
        events_[count_++] = event;
        return true;
    }
    void clear() { count_ = 0; }
    std::span<const SimulationEvent> events() const { return {events_.data(), count_}; }
    std::size_t overflowed() const { return overflowed_; }

private:
    std::array<SimulationEvent, kCapacity> events_{};
    std::size_t count_ = 0;
    std::size_t overflowed_ = 0;
};

} // namespace circuit::simulation

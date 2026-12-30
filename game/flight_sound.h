#pragma once

#include "simulation/aircraft_configuration.h"
#include "simulation/aircraft_state.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <span>

namespace circuit::game {

/// What can be heard of a flight. Everything is 0 to 1 except the speed.
struct SoundState {
    double engine = 0.0; ///< Idle to full power, without afterburner.
    double burner = 0.0;
    double airspeed_m_s = 0.0;
    double rolling_m_s = 0.0; ///< Wheels on the ground; 0 in the air.
    double volume = 0.0;
};

SoundState sound_state(const simulation::AircraftConfiguration& aircraft,
                       const simulation::AircraftState& state, double volume);

/// Computes engine, wind and wheels from the flight, without recordings. set() belongs to the main thread and
/// fill() to the audio thread (docs/decisions/0008-sound.md).
class FlightSound {
public:
    static constexpr int kSampleRate = 48'000;

    enum class Engine { kJet, kPiston };

    explicit FlightSound(Engine engine) : engine_(engine) {}

    void set(const SoundState& state);

    /// The next samples, one channel, within -1 to 1. Does not allocate, lock or wait.
    void fill(std::span<float> samples) noexcept;

private:
    enum Input { kPower, kBurner, kAirspeed, kRolling, kVolume, kInputs };

    float noise() noexcept;
    float engine_sample() noexcept;

    Engine engine_;
    std::array<std::atomic<float>, kInputs> wanted_{};

    // From here on only the audio thread.
    std::array<float, kInputs> now_{}; ///< Follows wanted_ gradually.
    std::uint32_t random_ = 0x9E3779B9U;
    float shaft_ = 0.0F; ///< Phase in turns.
    float whine_ = 0.0F;
    float rumble_low_ = 0.0F;
    float rumble_ = 0.0F;
    float wind_low_ = 0.0F;
    float wind_ = 0.0F;
    float wheels_low_ = 0.0F;
    float wheels_ = 0.0F;
};

} // namespace circuit::game

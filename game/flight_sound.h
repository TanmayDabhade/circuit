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
    double helmet = 0.0; ///< 1: heard by the pilot, under a helmet with earphones. 0: from outside.
    double rain = 0.0;   ///< 0 to 1: how much of it falls.
};

SoundState sound_state(const simulation::AircraftConfiguration& aircraft,
                       const simulation::AircraftState& state, double volume,
                       const glm::dvec3& wind_ecef_m_s = glm::dvec3(0.0));

/// Computes engine, wind and wheels from the flight, without recordings. set() belongs to the main thread and
/// fill() to the audio thread (docs/decisions/0008-sound.md).
class FlightSound {
public:
    static constexpr int kSampleRate = 48'000;

    enum class Engine { kJet, kPiston };

    explicit FlightSound(Engine engine) : engine_(engine) {}

    void set(const SoundState& state);

    /// Trigger a short acquisition tone or a launch transient from the main thread.
    void acquired() { acquisitions_.fetch_add(1, std::memory_order_relaxed); }
    void launched() { launches_.fetch_add(1, std::memory_order_relaxed); }

    /// The radio opens for a message. For the main thread.
    void open_radio() { radio_calls_.fetch_add(1, std::memory_order_relaxed); }

    /// The next samples, one channel, within -1 to 1. Does not allocate, lock or wait.
    void fill(std::span<float> samples) noexcept;

private:
    enum Input { kPower, kBurner, kAirspeed, kRolling, kVolume, kHelmet, kRain, kInputs };

    float noise() noexcept;
    float engine_sample() noexcept;
    float radio_sample() noexcept;

    Engine engine_;
    std::array<std::atomic<float>, kInputs> wanted_{};
    std::atomic<std::uint32_t> radio_calls_{0};

    std::atomic<std::uint32_t> acquisitions_{0}, launches_{0};
    // From here on only the audio thread.
    std::uint32_t acquired_heard_ = 0, launched_heard_ = 0;
    int chirp_left_ = 0, launch_left_ = 0;
    float jet_low_ = 0, jet_noise_ = 0;
    float chirp_phase_ = 0;
    std::array<float, kInputs> now_{}; ///< Follows wanted_ gradually.
    std::uint32_t random_ = 0x9E3779B9U;
    float shaft_ = 0.0F; ///< Phase in turns.
    float whine_ = 0.0F;
    float rumble_low_ = 0.0F;
    float rumble_ = 0.0F;
    float wind_low_ = 0.0F;
    float wind_ = 0.0F;
    float rain_low_ = 0.0F;
    float rain_ = 0.0F;
    float wheels_low_ = 0.0F;
    float wheels_ = 0.0F;
    float helmet_low_ = 0.0F;
    float helmet_ = 0.0F;
    std::uint32_t radio_heard_ = 0;
    int radio_left_ = 0; ///< Samples.
    float radio_low_ = 0.0F;
    float radio_ = 0.0F;
    float radio_deep_low_ = 0.0F;
    float radio_deep_ = 0.0F;
};

} // namespace circuit::game

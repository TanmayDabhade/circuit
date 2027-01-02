// Levels and filters are guesses that nobody has listened to yet, let alone compared with a real
// aircraft. Firing and blade frequencies follow from the engine's speed.
#include "game/flight_sound.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <numbers>
#include <variant>

namespace circuit::game {
namespace {

constexpr float kStep = 1.0F / static_cast<float>(FlightSound::kSampleRate);
constexpr float kTurn = 2.0F * std::numbers::pi_v<float>;

/// Share of the way to the target covered in one sample.
constexpr float smoothing(float seconds) {
    return kStep / seconds;
}

/// A sine by its phase in turns.
float tone(float phase) {
    return std::sin(kTurn * phase);
}

void advance(float& phase, float frequency_hz) {
    phase += frequency_hz * kStep;
    phase -= std::floor(phase);
}

/// Two low-pass filters in a row; returns the noise that passes.
float low_pass(float input, float cutoff_hz, float& first, float& second) {
    const float share = std::min(kTurn * cutoff_hz * kStep, 1.0F);
    first += share * (input - first);
    second += share * (first - second);
    return second;
}

/// What a flight helmet with earphones, HGU-55/P, keeps out. Means of 18, 19, 25, 38, 42 and 53 dB from 125
/// to 4,000 Hz were found in a search result about its maker's data sheet, without the frequencies beside
/// them; the sheet itself could not be opened. Two filters at this frequency follow them within 5 dB from the
/// lowest on.
constexpr float kHelmetCutoffHz = 450.0F;
/// The 18 dB that it keeps out at every frequency would leave nothing to hear at a comfortable volume. Judged
/// by calculation, not by ear.
constexpr float kHelmetShare = 0.3F;

/// The hiss when a radio opens: short, and within the narrow band of aircraft radios.
constexpr int kRadioSamples = FlightSound::kSampleRate * 15 / 100;
constexpr float kRadioLowestHz = 300.0F;
constexpr float kRadioHighestHz = 3000.0F;
constexpr float kRadioLevel = 0.12F;

} // namespace

SoundState sound_state(const simulation::AircraftConfiguration& aircraft,
                       const simulation::AircraftState& state, double volume,
                       const glm::dvec3& wind_ecef_m_s) {
    SoundState sound;
    sound.volume = volume;
    const auto* jet = std::get_if<simulation::JetParameters>(&aircraft.engine);
    const bool burner = jet != nullptr && jet->wet_thrust_n > 0.0;
    if (state.fuel_kg > 0.0) { // The lever's last tenth is the afterburner, as in simulation/propulsion.cpp.
        sound.engine = burner ? std::min(state.throttle / 0.9, 1.0) : state.throttle;
        sound.burner = burner ? std::max((state.throttle - 0.9) / 0.1, 0.0) : 0.0;
    }
    sound.airspeed_m_s = glm::length(state.velocity_ecef_m_s - wind_ecef_m_s);
    sound.rolling_m_s = state.on_ground ? glm::length(state.velocity_ecef_m_s) : 0.0;
    return sound;
}

void FlightSound::set(const SoundState& state) {
    const auto put = [this](Input input, double value, double highest) {
        // A number that is not finite would stay in the filters for ever.
        const double safe = std::isfinite(value) ? std::clamp(value, 0.0, highest) : 0.0;
        wanted_[input].store(static_cast<float>(safe), std::memory_order_relaxed);
    };
    put(kPower, state.engine, 1.0);
    put(kBurner, state.burner, 1.0);
    put(kAirspeed, state.airspeed_m_s, 400.0);
    put(kRolling, state.rolling_m_s, 100.0);
    put(kVolume, state.volume, 1.0);
    put(kHelmet, state.helmet, 1.0);
    put(kRain, state.rain, 1.0);
}

float FlightSound::noise() noexcept {
    random_ ^= random_ << 13U; // Marsaglia's xorshift32.
    random_ ^= random_ >> 17U;
    random_ ^= random_ << 5U;
    return static_cast<float>(random_ >> 8U) / 8388608.0F - 1.0F;
}

float FlightSound::engine_sample() noexcept {
    const float power = now_[kPower];
    if (engine_ == Engine::kPiston) {
        // Four cylinders and two blades both give two beats per turn; 700 to 2,700 turns per minute.
        const float beats_hz = (700.0F + 2000.0F * power) / 60.0F * 2.0F;
        advance(shaft_, beats_hz / 2.0F); // Half the beat, for the unevenness between cylinders.
        const float beat = 0.25F * tone(shaft_) + 0.5F * tone(2.0F * shaft_) + 0.35F * tone(4.0F * shaft_) +
                           0.2F * tone(6.0F * shaft_) + 0.12F * tone(8.0F * shaft_);
        const float exhaust = low_pass(noise(), 300.0F + 500.0F * power, rumble_low_, rumble_);
        return (0.25F + 0.45F * power) * (beat + 0.8F * exhaust);
    }
    // The fan's whine over the roar of the exhaust.
    advance(shaft_, 700.0F + 1500.0F * power);
    advance(whine_, 1900.0F + 3100.0F * power);
    const float whine = 0.05F * tone(shaft_) + 0.025F * tone(whine_);
    const float burner = now_[kBurner];
    const float roar = low_pass(noise(), 150.0F + 700.0F * power - 350.0F * burner, rumble_low_, rumble_);
    return (0.4F + 0.6F * power) * whine + (0.3F + 2.2F * power * power + 3.0F * burner) * roar;
}

float FlightSound::radio_sample() noexcept {
    if (radio_left_ == 0) {
        return 0.0F;
    }
    --radio_left_;
    // Swells and fades, so that it does not click.
    const float swell = tone(0.5F * static_cast<float>(radio_left_) / static_cast<float>(kRadioSamples));
    const float hiss = noise();
    return kRadioLevel * swell *
           (low_pass(hiss, kRadioHighestHz, radio_low_, radio_) -
            low_pass(hiss, kRadioLowestHz, radio_deep_low_, radio_deep_));
}

void FlightSound::fill(std::span<float> samples) noexcept {
    // An engine takes its time; the rest only has to be too slow to click.
    constexpr std::array<float, kInputs> kSpeed = {smoothing(0.8F),  smoothing(0.3F),  smoothing(0.1F),
                                                   smoothing(0.05F), smoothing(0.05F), smoothing(0.05F),
                                                   smoothing(0.5F)};
    std::array<float, kInputs> wanted{};
    for (std::size_t i = 0; i < kInputs; ++i) {
        wanted[i] = wanted_[i].load(std::memory_order_relaxed);
    }
    if (const std::uint32_t calls = radio_calls_.load(std::memory_order_relaxed); calls != radio_heard_) {
        radio_heard_ = calls;
        radio_left_ = kRadioSamples;
    }
    constexpr int kChirp = kSampleRate / 5;
    constexpr int kLaunch = kSampleRate * 3 / 4;
    if (const auto count = acquisitions_.load(std::memory_order_relaxed); count != acquired_heard_) {
        acquired_heard_ = count;
        chirp_left_ = kChirp;
    }
    if (const auto count = launches_.load(std::memory_order_relaxed); count != launched_heard_) {
        launched_heard_ = count;
        launch_left_ = kLaunch;
    }
    for (float& sample : samples) {
        for (std::size_t i = 0; i < kInputs; ++i) {
            now_[i] += kSpeed[i] * (wanted[i] - now_[i]);
        }
        const float air = now_[kAirspeed] / 250.0F;
        const float wind =
            1.5F * std::min(air * air, 1.5F) * low_pass(noise(), 200.0F + 1500.0F * air, wind_low_, wind_);
        const float roll = now_[kRolling] / 80.0F;
        const float wheels =
            2.5F * std::min(roll, 1.0F) * low_pass(noise(), 60.0F + 120.0F * roll, wheels_low_, wheels_);
        // Drops on metal and glass: a high, even patter, louder the faster they are met. Estimated.
        float patter = 0.0F;
        if (now_[kRain] > 1e-3F) {
            const float drops = noise();
            patter = now_[kRain] * (0.10F + 0.35F * std::min(air, 1.0F)) *
                     (drops - low_pass(drops, 1800.0F, rain_low_, rain_));
        }
        float sum = engine_sample() + wind + wheels + patter;
        if (chirp_left_ > 0) {
            advance(chirp_phase_, 960.F);
            sum += 0.14F * tone(chirp_phase_) * tone(0.5F * static_cast<float>(--chirp_left_) / kChirp);
        }
        if (launch_left_ > 0) {
            const float remaining = static_cast<float>(--launch_left_) / kLaunch;
            sum += 2.4F * remaining * std::min(1.F, 40.F * (1.F - remaining)) *
                   low_pass(noise(), 350.F + 1700.F * remaining, jet_low_, jet_noise_);
        }
        const float outside = now_[kVolume] * sum;
        // Louder than the loudest only gets rounder.
        const float open = outside / (1.0F + std::abs(outside));
        const float muffled = kHelmetShare * low_pass(open, kHelmetCutoffHz, helmet_low_, helmet_);
        sample = open + now_[kHelmet] * (muffled - open) + now_[kVolume] * radio_sample();
    }
}

} // namespace circuit::game

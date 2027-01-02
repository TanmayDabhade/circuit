#include "game/moist_air.h"

#include "simulation/standard_atmosphere.h"

#include <algorithm>
#include <cmath>

namespace circuit::game {
namespace {

constexpr double kFreezingK = 273.15;
constexpr double kVapourGas_j_kg_k = 461.5;
constexpr double kAirHeat_j_kg_k = 1004.0;
constexpr double kAdiabatic = 0.2857; ///< R / cp of dry air.

} // namespace

double saturation_pressure_pa(double temperature_k) {
    const double celsius = temperature_k - kFreezingK;
    return 611.2 * std::exp(17.62 * celsius / (243.12 + celsius));
}

double relative_humidity(double height_m, const rendering::CloudLayer& clouds) {
    const double cover = std::min(clouds.cover, 0.8);
    const double ground = 0.50 + 0.30 * cover;
    const double aloft = 0.40;
    if (clouds.cover <= 0.0) {
        return std::lerp(ground, aloft, std::clamp(height_m / 4000.0, 0.0, 1.0));
    }
    const double base = 0.75 + 0.2 * cover;
    if (height_m < clouds.base_m) {
        return std::lerp(ground, base, std::clamp(height_m / clouds.base_m, 0.0, 1.0));
    }
    return std::lerp(base, aloft, std::clamp((height_m - clouds.top_m) / 1500.0, 0.0, 1.0));
}

MoistAir moist_air(double height_m, const rendering::CloudLayer& clouds) {
    const simulation::EnvironmentState dry = simulation::standard_atmosphere(height_m);
    return {dry.temperature_k, dry.static_pressure_pa,
            relative_humidity(height_m, clouds) * saturation_pressure_pa(dry.temperature_k)};
}

double condensed_kg_m3(const MoistAir& air, double pressure_drop) {
    const double left = 1.0 - std::clamp(pressure_drop, 0.0, 0.9);
    const double temperature_k = air.temperature_k * std::pow(left, kAdiabatic);
    const double excess_pa = air.vapour_pa * left - saturation_pressure_pa(temperature_k);
    return std::max(excess_pa, 0.0) / (kVapourGas_j_kg_k * temperature_k);
}

bool leaves_contrail(const MoistAir& air) {
    constexpr double kWaterPerFuel = 1.25;     // kg per kg of kerosene.
    constexpr double kFuelHeat_j_kg = 43.2e6;  // Lower heating value.
    constexpr double kOverallEfficiency = 0.3; // Share of the heat that moves the aircraft. Estimated.
    constexpr double kWaterToAir = 0.622;      // Ratio of their molar masses.
    const double slope_pa_k = kWaterPerFuel * kAirHeat_j_kg_k * air.pressure_pa /
                              (kWaterToAir * kFuelHeat_j_kg * (1.0 - kOverallEfficiency));
    // The line comes closest to saturation where both are equally steep.
    double low_k = 200.0;
    double high_k = 320.0;
    for (int i = 0; i < 40; ++i) {
        const double middle_k = (low_k + high_k) / 2.0;
        const double steep =
            (saturation_pressure_pa(middle_k + 0.01) - saturation_pressure_pa(middle_k - 0.01)) / 0.02;
        (steep < slope_pa_k ? low_k : high_k) = middle_k;
    }
    const double touch_k = std::max(low_k, air.temperature_k);
    return air.vapour_pa + slope_pa_k * (touch_k - air.temperature_k) >= saturation_pressure_pa(touch_k);
}

} // namespace circuit::game

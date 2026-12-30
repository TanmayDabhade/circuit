#include "simulation/standard_atmosphere.h"

#include <algorithm>
#include <cmath>

namespace circuit::simulation {

EnvironmentState standard_atmosphere(double height_m) {
    // ISO 2533. Integrate hydrostatic balance through the lapse layer, then the isothermal layer.
    constexpr double kGasConstant = 287.05287;
    constexpr double kLapseKPerM = 0.0065;
    constexpr double kTropopauseM = 11000.0;
    const double height = std::clamp(height_m, 0.0, 20000.0);
    EnvironmentState air;
    const double base_k = air.temperature_k;
    air.temperature_k -= kLapseKPerM * std::min(height, kTropopauseM);
    air.static_pressure_pa *=
        std::pow(air.temperature_k / base_k, kStandardGravityM_s2 / (kGasConstant * kLapseKPerM));
    const double rt = kGasConstant * air.temperature_k;
    if (height > kTropopauseM) {
        air.static_pressure_pa *= std::exp(-kStandardGravityM_s2 * (height - kTropopauseM) / rt);
    }
    air.air_density_kg_m3 = air.static_pressure_pa / rt;
    air.speed_of_sound_m_s = std::sqrt(1.4 * rt);
    return air;
}

} // namespace circuit::simulation

#pragma once

#include "engine/rendering/clouds.h"

#include <array>
#include <cstddef>
#include <glm/common.hpp>
#include <string_view>

namespace circuit::game {

/// How cloudy it is, in the words of aviation weather reports.
enum class CloudCover { kClear, kFew, kScattered, kBroken, kOvercast, kRain };

inline constexpr std::array<std::string_view, 6> kCloudCoverNames{"clear",  "few",      "scattered",
                                                                  "broken", "overcast", "rain"};

inline std::string_view name_of(CloudCover cover) {
    return kCloudCoverNames.at(static_cast<std::size_t>(cover));
}

/// Fair weather cumulus. In reports few means 1 to 2 eighths of the sky, scattered 3 to 4, broken 5 to 7 (WMO
/// code table 2700 and ICAO Annex 3). Heights are estimated: a base between 3,000 and 5,000 ft is usual on a
/// summer's day, and much lower in rain. Overcast, 8 eighths, has no gaps.
inline rendering::CloudLayer cloud_layer(CloudCover cover) {
    switch (cover) {
    case CloudCover::kClear:
        break;
    case CloudCover::kFew:
        return {0.20, 1500.0, 2700.0};
    case CloudCover::kScattered:
        return {0.44, 1400.0, 3000.0};
    case CloudCover::kBroken:
        return {0.75, 1200.0, 3000.0};
    case CloudCover::kOvercast:
        return {1.35, 1300.0, 3200.0};
    case CloudCover::kRain:
        return {1.35, 900.0, 3800.0};
    }
    return {};
}

/// What closed clouds do to light and air at some height.
struct Gloom {
    double shade = 0.0;      ///< The share of the sun that they keep away.
    double haze_per_m = 0.0; ///< How much denser the air is than on a clear day.
    double rain = 0.0;       ///< 0 to 1, how much falls.
};

inline Gloom gloom(CloudCover cover, double height_m) {
    if (cover != CloudCover::kOvercast && cover != CloudCover::kRain) {
        return {};
    }
    const rendering::CloudLayer layer = cloud_layer(cover);
    // From the base to the middle of the clouds it gets brighter, and the rain forms.
    const double below = 1.0 - glm::smoothstep(layer.base_m, (layer.base_m + layer.top_m) / 2.0, height_m);
    // One sees 7 km in moderate rain, and 25 km below high clouds: what is left of light after that is 5%.
    // Both are estimated.
    const bool rains = cover == CloudCover::kRain;
    return {0.97 * below, below * 3.0 / (rains ? 7'000.0 : 25'000.0), rains ? below : 0.0};
}

} // namespace circuit::game

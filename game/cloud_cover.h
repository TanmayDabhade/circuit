#pragma once

#include "engine/rendering/clouds.h"

#include <array>
#include <cstddef>
#include <string_view>

namespace circuit::game {

/// How cloudy it is, in the words of aviation weather reports.
enum class CloudCover { kClear, kFew, kScattered, kBroken };

inline constexpr std::array<std::string_view, 4> kCloudCoverNames{"clear", "few", "scattered", "broken"};

inline std::string_view name_of(CloudCover cover) {
    return kCloudCoverNames.at(static_cast<std::size_t>(cover));
}

/// Fair weather cumulus. In reports few means 1 to 2 eighths of the sky, scattered 3 to 4, broken 5 to 7 (WMO
/// code table 2700 and ICAO Annex 3). Heights are estimated: a base between 3,000 and 5,000 ft is usual on a
/// summer's day.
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
    }
    return {};
}

} // namespace circuit::game

#pragma once

#include <cstddef>
#include <cstdint>
#include <glm/gtc/type_precision.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace circuit::rendering {

/// A layer of cumulus clouds. Heights are above sea level.
struct CloudLayer {
    double cover = 0.0; ///< Share of the sky over an endless layer. At 0 there are none, above 1 no gaps.
    double base_m = 1400.0;
    double top_m = 2900.0; ///< Of the tallest.
};

/// The pattern of the clouds repeats after this many metres, east and south.
inline constexpr double kCloudPeriodM = 65536.0;

/// Where there are clouds, as a picture of `size` by `size` points over one period. Red: of all points, the
/// share `s` has a value below `s`, so that the clouds are where it exceeds 1 - cover. Green: how high they
/// grow there, 0 to 1. Blue and alpha are not used.
std::vector<glm::u8vec4> cloud_map(std::size_t size);

/// What clouds are made of: a cube with `size` points on each side that repeats. Red: billows, green: finer
/// ones. 0 to 1.
std::vector<glm::u8vec2> cloud_billows(std::size_t size);

/// The share of a cloud in front of a distance: where a ray enters the layer and where it leaves it for the
/// first time, in metres along the ray, over a round Earth. Empty, with the end before the start, if it
/// misses. `height_m` is the eye's above sea level, `up` the sine of the ray's elevation. shaders/clouds.mat
/// does the same.
struct RaySpan {
    double from_m = 0.0;
    double to_m = -1.0;
};
RaySpan ray_through_layer(double height_m, double up, const CloudLayer& layer);

} // namespace circuit::rendering

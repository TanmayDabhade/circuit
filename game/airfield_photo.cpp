#include "game/airfield_photo.h"

#include "game/text_canvas.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/exponential.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <optional>

namespace circuit::game {
namespace {

constexpr glm::vec3 kHaze{0.71F, 0.78F, 0.85F};
constexpr glm::vec3 kSky{0.34F, 0.53F, 0.76F};
constexpr double kHazeM = 26'000.0; ///< Where most of the ground has gone.
/// Towards the sun, in the picture's own frame: from behind the left shoulder.
constexpr double kShadowPerHeight = 1.1;

/// 0 to 1, always the same for the same place.
double noise(glm::dvec2 at) {
    const auto corner = [](double x, double y) {
        // Unsigned, because the products are meant to wrap.
        auto bits = static_cast<std::uint32_t>(static_cast<std::int32_t>(x)) * 374761393U +
                    static_cast<std::uint32_t>(static_cast<std::int32_t>(y)) * 668265263U;
        bits = (bits ^ (bits >> 13U)) * 1274126177U;
        return static_cast<double>((bits ^ (bits >> 16U)) & 0xFFFFU) / 65535.0;
    };
    const glm::dvec2 low = glm::floor(at);
    const glm::dvec2 part = glm::smoothstep(glm::dvec2(0.0), glm::dvec2(1.0), at - low);
    return glm::mix(glm::mix(corner(low.x, low.y), corner(low.x + 1.0, low.y), part.x),
                    glm::mix(corner(low.x, low.y + 1.0), corner(low.x + 1.0, low.y + 1.0), part.x), part.y);
}

/// How much of a stripe covers a pixel that is `pixel_m` wide.
float coverage(double distance_m, double half_width_m, double pixel_m) {
    return static_cast<float>(std::clamp((half_width_m - distance_m) / pixel_m + 0.5, 0.0, 1.0) *
                              std::min(1.0, 2.0 * half_width_m / pixel_m));
}

} // namespace

void AirfieldPhoto::request(const world::Airfield& airfield, glm::uvec2 size_px) {
    size_px = glm::max(size_px, glm::uvec2(8));
    if (airfield.ident == airfield_.ident && size_px == glm::uvec2(image_.width, image_.height)) {
        return;
    }
    airfield_ = airfield;
    layout_ = world::airport_layout(airfield);
    buildings_ = world::airport_buildings(airfield);
    // From beyond the apron, along the runway: the buildings are in front and all of the runway is behind
    // them.
    const double side = airfield.apron_side;
    const double length = std::max(airfield.length_m, 1500.0);
    eye_m_ = {side * (500.0 + 0.42 * length), -0.62 * length, 120.0 + 0.24 * length};
    const glm::dvec3 target(side * 40.0, -0.04 * length, 0.0);
    forward_ = glm::normalize(target - eye_m_);
    right_ = glm::normalize(glm::cross(forward_, glm::dvec3(0.0, 0.0, 1.0)));
    up_ = glm::cross(right_, forward_);
    image_ = {size_px.x, size_px.y, std::vector<std::uint8_t>(std::size_t{4} * size_px.x * size_px.y)};
    // As close as the whole airfield allows, a little below the middle, so that some country is behind it.
    px_per_unit_ = 1.0;
    centre_px_ = {};
    glm::vec2 low(1e9F);
    glm::vec2 high(-1e9F);
    const auto include = [&](const world::FieldPositionM& from, const world::FieldPositionM& to,
                             double up_m) {
        for (const auto& corner :
             {from, to, world::FieldPositionM(from.x, to.y), world::FieldPositionM(to.x, from.y)}) {
            const glm::vec2 px = px_from_field(corner, up_m);
            low = glm::min(low, px);
            high = glm::max(high, px);
        }
    };
    for (const world::Pavement& each : layout_.pavements) {
        include(each.from_m, each.to_m, 0.0);
    }
    for (const world::Building& each : buildings_) {
        include(each.from_m, each.to_m, each.height_m);
    }
    const glm::dvec2 size(size_px);
    const glm::dvec2 scale = glm::dvec2(0.92, 0.70) * size / glm::dvec2(high - low);
    px_per_unit_ = std::min(scale.x, scale.y);
    centre_px_ = size * glm::dvec2(0.5, 0.56) - glm::dvec2(low + high) / 2.0 * px_per_unit_;
    terrain_.clear();
    next_row_ = 0;
    finished_.reset();
    busy_ = true;
}

glm::dvec3 AirfieldPhoto::ray(glm::dvec2 px) const {
    const glm::dvec2 off = (px - centre_px_) / px_per_unit_;
    return forward_ + right_ * off.x - up_ * off.y;
}

glm::vec2 AirfieldPhoto::px_from_field(const world::FieldPositionM& position, double up_m) const {
    const glm::dvec3 way = glm::dvec3(position, up_m) - eye_m_;
    const double ahead = std::max(glm::dot(way, forward_), 1.0);
    return centre_px_ + glm::dvec2(glm::dot(way, right_), -glm::dot(way, up_)) / ahead * px_per_unit_;
}

glm::vec3 AirfieldPhoto::terrain_color(const world::FieldPositionM& position) const {
    const world::TerrainSample sample = world_->at(world::map_from_field(airfield_, position));
    if (sample.water) {
        return {0.13F, 0.27F, 0.38F};
    }
    glm::vec3 color = glm::mix(glm::vec3(0.38F, 0.45F, 0.25F), glm::vec3(0.45F, 0.42F, 0.34F),
                               static_cast<float>(glm::smoothstep(500.0, 1800.0, sample.height_m)));
    color = glm::mix(color, glm::vec3(0.72F, 0.61F, 0.43F), static_cast<float>(sample.desert));
    return glm::mix(color, glm::vec3(0.19F, 0.29F, 0.16F), 0.85F * static_cast<float>(sample.forest));
}

void AirfieldPhoto::sample_row() {
    const int columns = static_cast<int>(image_.width) / kCell + 2;
    const int row = static_cast<int>(terrain_.size()) / columns;
    terrain_.reserve(static_cast<std::size_t>(columns) * (image_.height / kCell + 2));
    for (int column = 0; column < columns; ++column) {
        const glm::dvec3 way = ray(glm::dvec2(column, row) * static_cast<double>(kCell));
        // The world does not go on for ever, and far away one colour is like another.
        const double distance = way.z < -1e-3 ? std::min(eye_m_.z / -way.z, 60'000.0) : 60'000.0;
        terrain_.push_back(terrain_color(glm::dvec2(eye_m_ + way * distance)));
    }
}

glm::vec3 AirfieldPhoto::ground_color(const world::FieldPositionM& position, glm::vec3 terrain,
                                      double pixel_m) const {
    const double half_width = airfield_.runway_width_m() / 2.0;
    const double half_length = airfield_.length_m / 2.0;
    const double across = std::abs(position.x);
    const double to_end = half_length - std::abs(position.y);
    glm::vec3 color = terrain;
    // Broad patches, tufts, and the mown strip beside the runway.
    color *= static_cast<float>(0.82 + 0.24 * noise(position / 140.0) + 0.14 * noise(position / 17.0));
    if (across < 75.0 && to_end > -60.0) {
        color = glm::mix(color, glm::vec3(0.47F, 0.53F, 0.31F), 0.45F);
    }
    if (across < 1'000.0 && to_end > -100.0) {
        const auto paved = std::ranges::find_if(layout_.pavements,
                                                [&](const auto& each) { return each.contains(position); });
        if (paved != layout_.pavements.end()) {
            const auto worn = static_cast<float>(0.94 + 0.12 * noise(position / 9.0));
            switch (paved->kind) {
            case world::Pavement::Kind::kRunway: {
                const double lateral = std::abs(position.x - (paved->from_m.x + paved->to_m.x) * .5);
                color = glm::vec3(0.25F, 0.26F, 0.28F) * worn;
                // Rubber where the wheels touch.
                if (to_end > 150.0 && to_end < 750.0) {
                    color *= 1.0F - 0.35F * coverage(lateral, 6.0, 6.0);
                }
                float white = coverage(std::abs(lateral - (half_width - 1.5)), 0.45, pixel_m);
                if (to_end > 60.0 && std::fmod(position.y + 10'000.0, 50.0) < 30.0) {
                    white = std::max(white, coverage(lateral, 0.45, pixel_m));
                }
                if (to_end > 6.0 && to_end < 36.0 && lateral > 1.5 && lateral < half_width - 3.0) {
                    white = std::max(white, 0.55F);
                }
                if (std::abs(to_end - 322.5) < 22.5) {
                    white = std::max(white, coverage(std::abs(lateral - 9.0), 3.0, pixel_m));
                }
                color = glm::mix(color, glm::vec3(0.93F), white);
                break;
            }
            case world::Pavement::Kind::kTaxiway:
                color = glm::vec3(0.50F, 0.51F, 0.51F) * worn;
                break;
            case world::Pavement::Kind::kApron:
                color = glm::vec3(0.62F, 0.62F, 0.60F) * worn;
                break;
            }
        }
    }
    return color;
}

void AirfieldPhoto::paint_row(int y) {
    const std::size_t columns = image_.width / kCell + 2;
    while (terrain_.size() / columns < static_cast<std::size_t>(y / kCell) + 2) {
        sample_row();
    }
    const std::size_t above = static_cast<std::size_t>(y / kCell) * columns;
    const float down = static_cast<float>(y % kCell) / static_cast<float>(kCell);
    for (int x = 0; x < static_cast<int>(image_.width); ++x) {
        const glm::dvec3 way = ray({x + 0.5, y + 0.5});
        glm::vec3 color;
        if (way.z > -1e-3) {
            color = glm::mix(kHaze, kSky, static_cast<float>(std::clamp(way.z * 3.5, 0.0, 1.0)));
        } else {
            const double distance = eye_m_.z / -way.z;
            const std::size_t at = above + static_cast<std::size_t>(x / kCell);
            const float part = static_cast<float>(x % kCell) / static_cast<float>(kCell);
            const glm::vec3 terrain =
                glm::mix(glm::mix(terrain_[at], terrain_[at + 1], part),
                         glm::mix(terrain_[at + columns], terrain_[at + columns + 1], part), down);
            const glm::dvec2 place(eye_m_ + way * distance);
            color = distance < 9'000.0 ? ground_color(place, terrain, distance / px_per_unit_) : terrain;
            color = glm::mix(color, kHaze, static_cast<float>(1.0 - std::exp(-distance / kHazeM * 2.0)));
        }
        std::uint8_t* const pixel =
            &image_.rgba[4 * (static_cast<std::size_t>(y) * image_.width + static_cast<std::size_t>(x))];
        for (int i = 0; i < 3; ++i) {
            pixel[i] = static_cast<std::uint8_t>(glm::clamp(color[i], 0.0F, 1.0F) * 255.999F);
        }
        pixel[3] = 255;
    }
}

void AirfieldPhoto::add_buildings() {
    TextCanvas canvas({image_.width, image_.height});
    canvas.copy(image_, {0, 0});
    const double side = airfield_.apron_side;
    // Far ones first.
    std::ranges::sort(buildings_, std::greater{}, [this](const world::Building& each) {
        return glm::distance(glm::dvec2(eye_m_), (each.from_m + each.to_m) / 2.0);
    });
    const auto quad = [&](std::array<glm::dvec3, 4> corners, const TextColor& color) {
        std::array<glm::vec2, 4> px{};
        std::ranges::transform(corners, px.begin(),
                               [&](const glm::dvec3& at) { return px_from_field(glm::dvec2(at), at.z); });
        canvas.polygon(px, color);
    };
    for (const world::Building& each : buildings_) {
        const glm::dvec2 a = each.from_m;
        const glm::dvec2 b = each.to_m;
        const double top = each.height_m;
        const glm::dvec2 shadow = glm::dvec2(-side * 0.75, 0.65) * (kShadowPerHeight * top);
        quad({glm::dvec3(a, 0.0), {b.x, a.y, 0.0}, glm::dvec3(b, 0.0), {a.x, b.y, 0.0}},
             {0.05F, 0.06F, 0.08F, 0.5F});
        quad({glm::dvec3(a + shadow, 0.0),
              {b.x + shadow.x, a.y + shadow.y, 0.0},
              glm::dvec3(b + shadow, 0.0),
              {a.x + shadow.x, b.y + shadow.y, 0.0}},
             {0.05F, 0.06F, 0.08F, 0.45F});
        // The eye is beyond the apron's side and before the runway's middle, so it sees two walls and the
        // roof.
        const double x = side > 0.0 ? b.x : a.x;
        const double y = eye_m_.y < a.y ? a.y : b.y;
        const bool tower = each.kind == world::Building::Kind::kTower;
        const glm::vec3 paint = tower ? glm::vec3(0.80F, 0.79F, 0.75F) : glm::vec3(0.55F, 0.60F, 0.62F);
        const auto shade = [&](float light) {
            return TextColor{paint.r * light, paint.g * light, paint.b * light, 1.0F};
        };
        quad({glm::dvec3(x, a.y, 0.0), {x, b.y, 0.0}, {x, b.y, top}, {x, a.y, top}}, shade(1.0F));
        quad({glm::dvec3(a.x, y, 0.0), {b.x, y, 0.0}, {b.x, y, top}, {a.x, y, top}}, shade(0.72F));
        quad({glm::dvec3(a, top), {b.x, a.y, top}, glm::dvec3(b, top), {a.x, b.y, top}}, shade(1.18F));
        if (tower) {
            quad({glm::dvec3(x, a.y, 0.8 * top),
                  {x, b.y, 0.8 * top},
                  {x, b.y, 0.94 * top},
                  {x, a.y, 0.94 * top}},
                 {0.12F, 0.2F, 0.25F, 1.0F});
            quad({glm::dvec3(a.x, y, 0.8 * top),
                  {b.x, y, 0.8 * top},
                  {b.x, y, 0.94 * top},
                  {a.x, y, 0.94 * top}},
                 {0.10F, 0.16F, 0.2F, 1.0F});
        }
    }
    image_ = canvas.image();
}

bool AirfieldPhoto::work(std::chrono::microseconds budget) {
    if (!busy_) {
        return false;
    }
    const auto until = std::chrono::steady_clock::now() + budget;
    do {
        if (next_row_ == static_cast<int>(image_.height)) {
            add_buildings();
            finished_ = std::make_shared<const core::Image>(image_);
            busy_ = false;
            return true;
        }
        paint_row(next_row_++);
    } while (std::chrono::steady_clock::now() < until);
    return false;
}

} // namespace circuit::game

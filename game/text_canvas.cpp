#include "game/text_canvas.h"

#include "engine/core/stroke_font.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <optional>
#include <utility>

namespace circuit::game {
namespace {

float distance(glm::vec2 point, const core::FontStroke& segment) {
    const glm::vec2 along = segment.to - segment.from;
    const float squared = glm::dot(along, along);
    const float t =
        squared > 0.0F ? glm::clamp(glm::dot(point - segment.from, along) / squared, 0.0F, 1.0F) : 0.0F;
    return glm::distance(point, segment.from + along * t);
}

} // namespace

TextCanvas::TextCanvas(glm::uvec2 size_px)
    : image_{size_px.x, size_px.y, std::vector<std::uint8_t>(std::size_t{4} * size_px.x * size_px.y)} {}

void TextCanvas::blend(int x, int y, const TextColor& color, float coverage) {
    if (x < 0 || y < 0 || std::cmp_greater_equal(x, image_.width) ||
        std::cmp_greater_equal(y, image_.height) || coverage <= 0.0F) {
        return;
    }
    std::uint8_t* const pixel =
        &image_.rgba[4 * (static_cast<std::size_t>(y) * image_.width + static_cast<std::size_t>(x))];
    const float above = color.a * std::min(coverage, 1.0F);
    const float below = static_cast<float>(pixel[3]) / 255.0F * (1.0F - above);
    const float alpha = above + below;
    if (alpha <= 0.0F) {
        return;
    }
    const std::array<float, 3> channels{color.r, color.g, color.b};
    for (std::size_t i = 0; i < 3; ++i) {
        const float mixed = (channels[i] * 255.0F * above + static_cast<float>(pixel[i]) * below) / alpha;
        pixel[i] = static_cast<std::uint8_t>(std::lround(mixed));
    }
    pixel[3] = static_cast<std::uint8_t>(std::lround(alpha * 255.0F));
}

void TextCanvas::fill(glm::vec2 from_px, glm::vec2 to_px, const TextColor& color) {
    const glm::ivec2 from = glm::max(glm::ivec2(glm::round(from_px)), glm::ivec2(0));
    const glm::ivec2 to = glm::min(glm::ivec2(glm::round(to_px)), glm::ivec2(image_.width, image_.height));
    // Most neighbours are alike, and copying the last result is many times faster than mixing again.
    using Pixel = std::array<std::uint8_t, 4>;
    std::optional<Pixel> last_before;
    Pixel last_after{};
    for (int y = from.y; y < to.y; ++y) {
        for (int x = from.x; x < to.x; ++x) {
            std::uint8_t* const pixel =
                &image_.rgba[4 * (static_cast<std::size_t>(y) * image_.width + static_cast<std::size_t>(x))];
            Pixel before{};
            std::memcpy(before.data(), pixel, before.size());
            if (before != last_before) {
                blend(x, y, color, 1.0F);
                last_before = before;
                std::memcpy(last_after.data(), pixel, last_after.size());
            } else {
                std::memcpy(pixel, last_after.data(), last_after.size());
            }
        }
    }
}

void TextCanvas::line(glm::vec2 from_px, glm::vec2 to_px, float width_px, const TextColor& color) {
    const float reach = width_px / 2.0F + 1.0F;
    // Pictures are thousands of pixels wide at most, so the limits fit an int.
    const glm::vec2 size(image_.width, image_.height);
    const glm::vec2 low = glm::clamp(glm::min(from_px, to_px) - reach, glm::vec2(0.0F), size);
    const glm::vec2 high = glm::clamp(glm::max(from_px, to_px) + reach, glm::vec2(0.0F), size);
    const core::FontStroke segment{from_px, to_px};
    for (int y = static_cast<int>(low.y); y < static_cast<int>(std::ceil(high.y)); ++y) {
        for (int x = static_cast<int>(low.x); x < static_cast<int>(std::ceil(high.x)); ++x) {
            blend(x, y, color, 0.5F + width_px / 2.0F - distance(glm::vec2(x, y) + 0.5F, segment));
        }
    }
}

void TextCanvas::set(std::uint32_t x, std::uint32_t y, const TextColor& color) {
    std::uint8_t* const pixel = &image_.rgba[4 * (std::size_t{y} * image_.width + x)];
    constexpr float kFull = 255.999F; // Truncates to 255 steps of the same width.
    pixel[0] = static_cast<std::uint8_t>(color.r * kFull);
    pixel[1] = static_cast<std::uint8_t>(color.g * kFull);
    pixel[2] = static_cast<std::uint8_t>(color.b * kFull);
    pixel[3] = 255;
}

void TextCanvas::polygon(std::span<const glm::vec2> corners_px, const TextColor& color) {
    if (corners_px.size() < 3) {
        return;
    }
    glm::vec2 low = corners_px.front();
    glm::vec2 high = low;
    float turn = 0.0F;
    for (std::size_t i = 0; i < corners_px.size(); ++i) {
        const glm::vec2 a = corners_px[i];
        const glm::vec2 b = corners_px[(i + 1) % corners_px.size()];
        low = glm::min(low, a);
        high = glm::max(high, a);
        turn += a.x * b.y - a.y * b.x;
    }
    const float inward = turn < 0.0F ? -1.0F : 1.0F;
    const glm::vec2 size(image_.width, image_.height);
    const glm::ivec2 from(glm::clamp(low - 1.0F, glm::vec2(0.0F), size));
    const glm::ivec2 to(glm::ceil(glm::clamp(high + 1.0F, glm::vec2(0.0F), size)));
    for (int y = from.y; y < to.y; ++y) {
        for (int x = from.x; x < to.x; ++x) {
            const glm::vec2 centre = glm::vec2(x, y) + 0.5F;
            float inside = 1.0F; // Distance to the nearest edge, positive within.
            for (std::size_t i = 0; i < corners_px.size() && inside > -0.5F; ++i) {
                const glm::vec2 a = corners_px[i];
                const glm::vec2 along = corners_px[(i + 1) % corners_px.size()] - a;
                const float length = glm::length(along);
                if (length > 0.0F) {
                    const glm::vec2 off = centre - a;
                    inside = std::min(inside, inward * (along.x * off.y - along.y * off.x) / length);
                }
            }
            blend(x, y, color, 0.5F + inside);
        }
    }
}

void TextCanvas::circle(glm::vec2 centre_px, float radius_px, float width_px, const TextColor& color) {
    const float reach = radius_px + width_px / 2.0F + 1.0F;
    for (int y = static_cast<int>(centre_px.y - reach); y <= static_cast<int>(centre_px.y + reach); ++y) {
        for (int x = static_cast<int>(centre_px.x - reach); x <= static_cast<int>(centre_px.x + reach); ++x) {
            const float off = std::abs(glm::distance(glm::vec2(x, y) + 0.5F, centre_px) - radius_px);
            blend(x, y, color, 0.5F + width_px / 2.0F - off);
        }
    }
}

void TextCanvas::disc(glm::vec2 centre_px, float radius_px, const TextColor& color) {
    line(centre_px, centre_px, 2.0F * radius_px, color);
}

void TextCanvas::copy(const core::Image& picture, glm::ivec2 left_top_px) {
    const auto left = static_cast<std::size_t>(left_top_px.x);
    const auto top = static_cast<std::size_t>(left_top_px.y);
    if (left + picture.width > image_.width || top + picture.height > image_.height) {
        return;
    }
    const std::size_t row_bytes = std::size_t{4} * picture.width;
    for (std::size_t row = 0; row < picture.height; ++row) {
        std::memcpy(&image_.rgba[4 * ((top + row) * image_.width + left)], &picture.rgba[row * row_bytes],
                    row_bytes);
    }
}

void TextCanvas::write(glm::vec2 left_top_px, float capital_px, std::string_view text,
                       const TextColor& color) {
    // Thinner lines would fade.
    const float half_stroke = std::max(core::kFontStrokeWidth * capital_px, 1.2F) / 2.0F;
    float left = left_top_px.x;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const std::string_view character = text.substr(i, 1);
        std::vector<core::FontStroke> segments = core::text_strokes(character);
        if (!segments.empty()) {
            glm::vec2 low(1e9F);
            glm::vec2 high(-1e9F);
            for (core::FontStroke& segment : segments) {
                for (glm::vec2* const end : {&segment.from, &segment.to}) {
                    *end = {left + end->x * capital_px, left_top_px.y + capital_px - end->y * capital_px};
                    low = glm::min(low, *end);
                    high = glm::max(high, *end);
                }
            }
            const glm::ivec2 from(glm::floor(low - half_stroke - 1.0F));
            const glm::ivec2 to(glm::ceil(high + half_stroke + 1.0F));
            for (int y = from.y; y <= to.y; ++y) {
                for (int x = from.x; x <= to.x; ++x) {
                    const glm::vec2 centre = glm::vec2(x, y) + 0.5F;
                    float nearest = 1e9F;
                    for (const core::FontStroke& segment : segments) {
                        nearest = std::min(nearest, distance(centre, segment));
                    }
                    blend(x, y, color, 0.5F + half_stroke - nearest);
                }
            }
        }
        left += text_width_px(character, capital_px);
    }
}

float text_width_px(std::string_view text, float capital_px) {
    return core::text_width(text) * capital_px;
}

std::vector<std::string> wrapped(std::string_view text, float capital_px, float width_px) {
    std::vector<std::string> lines;
    while (!text.empty()) {
        const std::size_t end = std::min(text.find(' '), text.size());
        const std::string_view word = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        if (word.empty()) {
            continue;
        }
        if (!lines.empty()) {
            std::string longer = lines.back() + ' ' + std::string(word);
            if (text_width_px(longer, capital_px) <= width_px) {
                lines.back() = std::move(longer);
                continue;
            }
        }
        lines.emplace_back(word);
    }
    return lines;
}

} // namespace circuit::game

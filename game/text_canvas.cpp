#include "game/text_canvas.h"

#include "engine/core/stroke_font.h"
#include "game/typeface_data.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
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

/// How much of each pixel lies inside an outline: every edge adds the area to its right, with the sign of its
/// direction, and a sum along the row gives the cover. Exact, and the same work for any shape.
class Coverage {
public:
    Coverage(glm::vec2 low, glm::vec2 high)
        : from_(glm::floor(low)), width_(static_cast<std::size_t>(std::ceil(high.x) - std::floor(low.x)) + 2),
          height_(static_cast<std::size_t>(std::ceil(high.y) - std::floor(low.y)) + 1),
          change_(width_ * height_) {}

    void edge(glm::vec2 a, glm::vec2 b) {
        a -= glm::vec2(from_);
        b -= glm::vec2(from_);
        const float way = a.y < b.y ? 1.0F : -1.0F;
        if (a.y > b.y) {
            std::swap(a, b);
        }
        const float height = b.y - a.y;
        if (height <= 0.0F) {
            return;
        }
        const float slope = (b.x - a.x) / height;
        for (float y = a.y; y < b.y;) {
            const float row = std::floor(y);
            const float next = std::min(row + 1.0F, b.y);
            add(static_cast<std::size_t>(row), a.x + slope * (y - a.y), a.x + slope * (next - a.y),
                way * (next - y));
            y = next;
        }
    }
    template <typename Blend> void each(Blend&& blend) const {
        for (std::size_t y = 0; y < height_; ++y) {
            float cover = 0.0F;
            for (std::size_t x = 0; x < width_; ++x) {
                cover += change_[y * width_ + x];
                if (std::abs(cover) > 0.002F) {
                    blend(from_.x + static_cast<int>(x), from_.y + static_cast<int>(y), std::abs(cover));
                }
            }
        }
    }

private:
    /// A piece of an edge within one row, `height` high.
    void add(std::size_t row, float x0, float x1, float height) {
        const float left = std::min(x0, x1);
        const float right = std::max(x0, x1);
        const float run = right - left;
        float* const line = &change_[row * width_];
        // The area to the right of the piece in each column, and what the columns before had already.
        float before = 0.0F;
        const auto first = static_cast<std::size_t>(left);
        const auto last = static_cast<std::size_t>(right);
        for (std::size_t x = first; x <= last && x + 1 < width_; ++x) {
            const float column = static_cast<float>(x);
            const float in = std::max(left, column);
            const float out = std::min(right, column + 1.0F);
            const float part = run > 1e-6F ? (out - in) / run : 1.0F;
            const float reached = run > 1e-6F ? (in - left) / run : 0.0F;
            const float cover = height * (reached + part * (column + 1.0F - (in + out) / 2.0F));
            line[x] += cover - before;
            before = cover;
        }
        if (last + 1 < width_) {
            line[last + 1] += height - before;
        }
    }

    glm::ivec2 from_;
    std::size_t width_;
    std::size_t height_;
    std::vector<float> change_;
};

struct Typeface {
    std::span<const GlyphOutline> glyphs;
    std::span<const OutlinePoint> points;
};
Typeface typeface(Weight weight) {
    return weight == Weight::kStrong ? Typeface{kStrongGlyphs, kStrongPoints}
                                     : Typeface{kRegularGlyphs, kRegularPoints};
}
const GlyphOutline& glyph(const Typeface& face, char character) {
    if (character == core::kSlashedZero) {
        character = '0';
    }
    const int index = character - kFirstGlyph;
    return face
        .glyphs[index >= 0 && std::cmp_less(index, kGlyphs) ? static_cast<std::size_t>(index)
                                                            : static_cast<std::size_t>('?' - kFirstGlyph)];
}

std::vector<std::string> broken(std::string_view text, float width_px,
                                const std::function<float(std::string_view)>& width_of) {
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
            if (width_of(longer) <= width_px) {
                lines.back() = std::move(longer);
                continue;
            }
        }
        lines.emplace_back(word);
    }
    return lines;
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

std::optional<std::pair<glm::vec2, glm::vec2>> inside_circle(glm::vec2 from, glm::vec2 to, float radius) {
    const glm::vec2 way = to - from;
    const float a = glm::dot(way, way);
    if (a == 0.0F) {
        return std::nullopt;
    }
    // Where |from + t * way| is the radius.
    const float b = glm::dot(from, way) / a;
    const float c = (glm::dot(from, from) - radius * radius) / a;
    const float root = b * b - c;
    if (root <= 0.0F) {
        return std::nullopt;
    }
    const float half = std::sqrt(root);
    const float enters = std::max(-b - half, 0.0F);
    const float leaves = std::min(-b + half, 1.0F);
    if (enters >= leaves) {
        return std::nullopt;
    }
    return std::pair{from + enters * way, from + leaves * way};
}

float text_width_px(std::string_view text, float capital_px) {
    return core::text_width(text) * capital_px;
}

std::vector<std::string> wrapped(std::string_view text, float capital_px, float width_px) {
    return broken(text, width_px, [&](std::string_view part) { return text_width_px(part, capital_px); });
}

float print_width_px(std::string_view text, float capital_px, Weight weight) {
    const Typeface face = typeface(weight);
    float units = 0.0F;
    for (const char character : text) {
        units += static_cast<float>(glyph(face, character).advance);
    }
    return units * capital_px / kCapitalUnits;
}

std::vector<std::string> wrapped_print(std::string_view text, float capital_px, float width_px,
                                       Weight weight) {
    return broken(text, width_px,
                  [&](std::string_view part) { return print_width_px(part, capital_px, weight); });
}

void TextCanvas::print(glm::vec2 left_top_px, float capital_px, std::string_view text, const TextColor& color,
                       Weight weight) {
    const Typeface face = typeface(weight);
    const float scale = capital_px / kCapitalUnits;
    // The line stands on whole pixels, which keeps its edge sharp.
    const float base = std::round(left_top_px.y + capital_px);
    float left = left_top_px.x;
    std::vector<std::pair<glm::vec2, glm::vec2>> edges;
    for (const char character : text) {
        const GlyphOutline& outline = glyph(face, character);
        const auto at = [&](const OutlinePoint& point) {
            return glm::vec2(left + scale * static_cast<float>(point.x),
                             base - scale * static_cast<float>(point.y));
        };
        edges.clear();
        glm::vec2 low(1e9F);
        glm::vec2 high(-1e9F);
        const auto go = [&](glm::vec2 from, glm::vec2 to) {
            edges.emplace_back(from, to);
            low = glm::min(low, glm::min(from, to));
            high = glm::max(high, glm::max(from, to));
        };
        const auto points = face.points.subspan(outline.first, outline.count);
        glm::vec2 last(0.0F);
        for (std::size_t i = 0; i < points.size(); ++i) {
            const glm::vec2 point = at(points[i]);
            if (points[i].kind == 1) {
                go(last, point);
            } else if (points[i].kind == 2 && i + 1 < points.size()) {
                const glm::vec2 end = at(points[++i]);
                // Within a tenth of a pixel of the curve: a chord is off by an eighth of its bend.
                const float bend = glm::length(last - 2.0F * point + end);
                const int parts = std::clamp(static_cast<int>(std::ceil(std::sqrt(bend / 0.4F))), 1, 16);
                glm::vec2 from = last;
                for (int part = 1; part <= parts; ++part) {
                    const float t = static_cast<float>(part) / static_cast<float>(parts);
                    const glm::vec2 to = glm::mix(glm::mix(last, point, t), glm::mix(point, end, t), t);
                    go(from, to);
                    from = to;
                }
                last = end;
                continue;
            }
            last = point;
        }
        if (!edges.empty()) {
            Coverage coverage(low, high);
            for (const auto& [from, to] : edges) {
                coverage.edge(from, to);
            }
            coverage.each([&](int x, int y, float cover) { blend(x, y, color, cover); });
        }
        if (character == core::kSlashedZero) {
            const auto across = [&](float x, float y) {
                return glm::vec2(left + x * scale * static_cast<float>(outline.advance),
                                 base - y * capital_px);
            };
            line(across(0.34F, 0.26F), across(0.66F, 0.74F), 0.09F * capital_px, color);
        }
        left += scale * static_cast<float>(outline.advance);
    }
}

void TextCanvas::shape(std::span<const glm::vec2> corners_px, const TextColor& color) {
    if (corners_px.size() < 3) {
        return;
    }
    glm::vec2 low = corners_px.front();
    glm::vec2 high = low;
    for (const glm::vec2 corner : corners_px) {
        low = glm::min(low, corner);
        high = glm::max(high, corner);
    }
    Coverage coverage(low, high);
    for (std::size_t i = 0; i < corners_px.size(); ++i) {
        coverage.edge(corners_px[i], corners_px[(i + 1) % corners_px.size()]);
    }
    coverage.each([&](int x, int y, float cover) { blend(x, y, color, cover); });
}

void TextCanvas::fill_round(glm::vec2 from_px, glm::vec2 to_px, float radius_px, const TextColor& color) {
    const glm::vec2 from = glm::round(from_px);
    const glm::vec2 to = glm::round(to_px);
    const float radius = std::min(radius_px, std::min(to.x - from.x, to.y - from.y) / 2.0F);
    const float edge = std::ceil(std::max(radius, 0.0F));
    fill({from.x, from.y + edge}, {to.x, to.y - edge}, color);
    fill({from.x + edge, from.y}, {to.x - edge, from.y + edge}, color);
    fill({from.x + edge, to.y - edge}, {to.x - edge, to.y}, color);
    for (const glm::vec2 corner :
         {from, glm::vec2(to.x - edge, from.y), glm::vec2(from.x, to.y - edge), to - edge}) {
        const glm::vec2 centre = glm::clamp(corner + edge / 2.0F, from + radius, to - radius);
        const glm::ivec2 first(corner);
        const int count = static_cast<int>(edge);
        for (int y = first.y; y < first.y + count; ++y) {
            for (int x = first.x; x < first.x + count; ++x) {
                blend(x, y, color, 0.5F + radius - glm::distance(glm::vec2(x, y) + 0.5F, centre));
            }
        }
    }
}

} // namespace circuit::game

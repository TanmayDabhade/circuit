#include "game/text_canvas.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <utility>

namespace circuit::game {
namespace {

// Each glyph is a list of strokes separated by spaces, each point two characters: x from '0' = 0 and y from
// 'e' = 0 on the baseline. Capitals are 12 high ('q'), small letters 8 ('m'), descenders reach -4 ('a').
// Straight lines join the points, or with '~' in front a smooth curve from the first to the last, and with
// '@' a closed one, that the other points pull towards them (a quadratic B-spline).
constexpr float kCapitalUnits = 12.0F;
constexpr float kStrokeUnits = 1.5F;
constexpr float kSideUnits = 1.5F; ///< Empty space on each side of a letter.
constexpr float kDigitUnits = 7.0F;
constexpr float kSpaceUnits = 3.0F;

struct Glyph {
    char character;
    std::string_view strokes;
};

constexpr std::string_view kUnknown = "0e6e6q0q0e";
constexpr std::array kGlyphs = std::to_array<Glyph>({
    {'0', "@0e7e7q0q"},
    {'1', "1n4q4e"},
    {'2', "~0n0q7q7k0e 0e7e"},
    {'3', "~0o0q7q7k3k ~3k7k7e0e0g"},
    {'4', "5e5q0h7h"},
    {'5', "6q1q1k ~1k3m7m7e0e0g"},
    {'6', "~6q0o0h @0e7e7l0l"},
    {'7', "0q7q2e"},
    {'8', "@1k6k6q1q @0e7e7k0k"},
    {'9', "~7n7g1e @0j7j7q0q"},
    {'A', "0e4q8e 1h7h"},
    {'B', "0e0q ~0q7q7k0k ~0k8k8e0e"},
    {'C', "~8n7q0q0e7e8h"},
    {'D', "0e0q ~0q8q8e0e"},
    {'E', "7q0q0e7e 0k6k"},
    {'F', "7q0q0e 0k6k"},
    {'G', "~8n7q0q0e8e8k 8k5k"},
    {'H', "0e0q 8e8q 0k8k"},
    {'I', "1e1q"},
    {'J', "5q5i ~5i5e0e0h"},
    {'K', "0e0q 7q0i 2k7e"},
    {'L', "0q0e7e"},
    {'M', "0e0q4h8q8e"},
    {'N', "0e0q8e8q"},
    {'O', "@0e8e8q0q"},
    {'P', "0e0q ~0q8q8j0j"},
    {'Q', "@0e8e8q0q 5h8e"},
    {'R', "0e0q ~0q8q8j0j 4j8e"},
    {'S', "~7n7q0q0k7k7e0e0h"},
    {'T', "0q8q 4q4e"},
    {'U', "0q0i ~0i0e8e8i 8i8q"},
    {'V', "0q4e8q"},
    {'W', "0q2e5q8e:q"},
    {'X', "0e8q 0q8e"},
    {'Y', "0q4k8q 4k4e"},
    {'Z', "0q8q0e8e"},
    {'a', "@0e6e6m0m 6m6e"},
    {'b', "0q0e @0e6e6m0m"},
    {'c', "~6k5m0m0e5e6g"},
    {'d', "6q6e @0e6e6m0m"},
    {'e', "0i6i ~6i6m0m0e5e6f"},
    {'f', "~5q2q2m 2m2e 0m5m"},
    {'g', "6m6e ~6e6a0a0b @0e6e6m0m"},
    {'h', "0e0q ~0i0m6m6i 6i6e"},
    {'i', "1e1m 1q1q"},
    {'j', "2m2d ~2d2a0a 2q2q"},
    {'k', "0e0q 5m0h 2j6e"},
    {'l', "1q1g ~1g1e3e"},
    {'m', "0e0m ~0i0m5m5i 5i5e ~5i5m:m:i :i:e"},
    {'n', "0e0m ~0i0m6m6i 6i6e"},
    {'o', "@0e6e6m0m"},
    {'p', "0m0a @0e6e6m0m"},
    {'q', "6m6a @0e6e6m0m"},
    {'r', "0e0m ~0i0m4m"},
    {'s', "~5l5m0m0i5i5e0e0f"},
    {'t', "2p2h ~2h2e5e 0m5m"},
    {'u', "0m0i ~0i0e6e6i 6m6e"},
    {'v', "0m3e6m"},
    {'w', "0m2e4l6e8m"},
    {'x', "0e6m 0m6e"},
    {'y', "0m3e 6m1a"},
    {'z', "0m6m0e6e"},
    {'.', "1e1e"},
    {',', "1f0c"},
    {':', "1f1f 1l1l"},
    {';', "1f0c 1l1l"},
    {'-', "0k5k"},
    {'+', "0k6k 3h3n"},
    {'/', "0d5r"},
    {'=', "0i6i 0m6m"},
    {'(', "~3r0n0h3c"},
    {')', "~0r3n3h0c"},
    {'[', "3r0r0c3c"},
    {']', "0r3r3c0c"},
    {'<', "6h0k6n"},
    {'>', "0h6k0n"},
    {'%', "0e8q @0m3m3q0q @5e8e8i5i"},
    {'\'', "1q1n"},
    {'"', "0q0n 3q3n"},
    {'!', "1q1i 1e1e"},
    {'?', "~0n0q6q6k3k3h 3e3e"},
    {'|', "1r1c"},
    {'_', "0c6c"},
});

struct Segment {
    glm::vec2 from;
    glm::vec2 to;
};

std::string_view strokes_of(char character) {
    const auto found = std::ranges::find(kGlyphs, character, &Glyph::character);
    return found != kGlyphs.end() ? found->strokes : kUnknown;
}

float width_units(char character) {
    if (character == ' ') {
        return kSpaceUnits;
    }
    if (character >= '0' && character <= '9') {
        return kDigitUnits;
    }
    int widest = 0;
    int column = -1; // Within a point: 0 is x, 1 is y.
    for (const char c : strokes_of(character)) {
        if (c == ' ' || c == '~' || c == '@') {
            column = -1;
            continue;
        }
        column = column == 0 ? 1 : 0;
        if (column == 0) {
            widest = std::max(widest, c - '0');
        }
    }
    return static_cast<float>(widest);
}

void add_curve(std::vector<Segment>& segments, glm::vec2 from, glm::vec2 pull, glm::vec2 to) {
    constexpr int kPieces = 8;
    glm::vec2 last = from;
    for (int i = 1; i <= kPieces; ++i) {
        const float t = static_cast<float>(i) / kPieces;
        const glm::vec2 next = glm::mix(glm::mix(from, pull, t), glm::mix(pull, to, t), t);
        segments.push_back({last, next});
        last = next;
    }
}

void add_stroke(std::vector<Segment>& segments, std::string_view stroke) {
    const char kind = stroke.front();
    if (kind == '~' || kind == '@') {
        stroke.remove_prefix(1);
    }
    std::vector<glm::vec2> points;
    for (std::size_t i = 0; i + 1 < stroke.size(); i += 2) {
        points.emplace_back(static_cast<float>(stroke[i] - '0'), static_cast<float>(stroke[i + 1] - 'e'));
    }
    const std::size_t count = points.size();
    if (kind == '@') {
        for (std::size_t i = 0; i < count; ++i) {
            const glm::vec2 pull = points[i];
            add_curve(segments, (points[(i + count - 1) % count] + pull) / 2.0F, pull,
                      (pull + points[(i + 1) % count]) / 2.0F);
        }
    } else if (kind == '~') {
        glm::vec2 from = points.front();
        for (std::size_t i = 1; i + 1 < count; ++i) {
            const glm::vec2 to = i + 2 == count ? points[i + 1] : (points[i] + points[i + 1]) / 2.0F;
            add_curve(segments, from, points[i], to);
            from = to;
        }
    } else {
        for (std::size_t i = 0; i + 1 < count; ++i) {
            segments.push_back({points[i], points[i + 1]});
        }
    }
}

std::vector<Segment> segments_of(char character) {
    std::vector<Segment> segments;
    std::string_view rest = strokes_of(character);
    while (!rest.empty()) {
        const std::size_t end = std::min(rest.find(' '), rest.size());
        add_stroke(segments, rest.substr(0, end));
        rest.remove_prefix(std::min(end + 1, rest.size()));
    }
    return segments;
}

float distance(glm::vec2 point, const Segment& segment) {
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
    for (int y = from.y; y < to.y; ++y) {
        for (int x = from.x; x < to.x; ++x) {
            blend(x, y, color, 1.0F);
        }
    }
}

void TextCanvas::write(glm::vec2 left_top_px, float capital_px, std::string_view text,
                       const TextColor& color) {
    const float unit = capital_px / kCapitalUnits;
    const float half_stroke = std::max(kStrokeUnits * unit, 1.2F) / 2.0F; // Thinner lines would fade.
    float left = left_top_px.x;
    for (const char character : text) {
        const float width = width_units(character);
        if (character != ' ') {
            std::vector<Segment> segments = segments_of(character);
            glm::vec2 low(1e9F);
            glm::vec2 high(-1e9F);
            for (Segment& segment : segments) {
                for (glm::vec2* const end : {&segment.from, &segment.to}) {
                    *end = {left + (kSideUnits + end->x) * unit, left_top_px.y + capital_px - end->y * unit};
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
                    for (const Segment& segment : segments) {
                        nearest = std::min(nearest, distance(centre, segment));
                    }
                    blend(x, y, color, 0.5F + half_stroke - nearest);
                }
            }
        }
        left += (width + 2.0F * kSideUnits) * unit;
    }
}

float text_width_px(std::string_view text, float capital_px) {
    float units = 0.0F;
    for (const char character : text) {
        units += width_units(character) + 2.0F * kSideUnits;
    }
    return units * capital_px / kCapitalUnits;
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

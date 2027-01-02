#pragma once

#include "game/glass_displays.h"
#include "game/text_canvas.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <string>
#include <string_view>

namespace circuit::game {

// What the pages of the colour displays are drawn with.

inline constexpr TextColor kBackground{0.010F, 0.014F, 0.020F, 1.0F};
inline constexpr TextColor kGreen{0.30F, 0.95F, 0.42F, 1.0F};
inline constexpr TextColor kDim{0.32F, 0.52F, 0.58F, 1.0F};
inline constexpr TextColor kCyan{0.35F, 0.85F, 0.98F, 1.0F};
inline constexpr TextColor kInk{0.88F, 0.91F, 0.92F, 1.0F};
inline constexpr TextColor kMagenta{1.0F, 0.42F, 0.92F, 1.0F}; ///< The course to fly.
inline constexpr TextColor kAmber{1.0F, 0.72F, 0.15F, 1.0F};
inline constexpr TextColor kAlarm{1.0F, 0.28F, 0.20F, 1.0F};
inline constexpr TextColor kSky{0.10F, 0.33F, 0.62F, 1.0F};
inline constexpr TextColor kEarth{0.34F, 0.22F, 0.12F, 1.0F};
inline constexpr TextColor kBox{0.02F, 0.03F, 0.04F, 1.0F};
/// Between the parts of a display that the pilot divides.
inline constexpr TextColor kPortalLine{0.10F, 0.42F, 0.48F, 1.0F};
inline constexpr TextColor kFuelViolet{0.72F, 0.42F, 0.95F, 1.0F};
inline constexpr double kMetersPerMile = 1852.0;

/// Draws in units of a hundredth of the display's height, from its middle: x right, y down.
class Pen {
public:
    Pen(TextCanvas& canvas, const GlassDisplay& display)
        : canvas_(&canvas), from_(display.sheet_from), size_(display.sheet_size), unit_(size_.y / 100.0F) {}

    float half_width() const { return size_.x / size_.y * 50.0F; }
    void line(glm::vec2 from, glm::vec2 to, const TextColor& color, float width = 0.55F) {
        // Nothing may reach the neighbour on the sheet.
        const glm::vec2 edge(half_width() - 1.0F, 49.0F);
        if (clip(from, to, edge)) {
            canvas_->line(at(from), at(to), std::max(width * unit_, 1.2F), color);
        }
    }
    void fill(glm::vec2 from, glm::vec2 to, const TextColor& color) {
        const glm::vec2 edge(half_width(), 50.0F);
        from = glm::clamp(from, -edge, edge);
        to = glm::clamp(to, -edge, edge);
        if (to.x > from.x && to.y > from.y) {
            canvas_->fill(at(from), at(to), color);
        }
    }
    void text(glm::vec2 middle, float capital, std::string_view text, const TextColor& color) {
        const float width = text_width_px(text, capital * unit_);
        canvas_->write(at(middle) - glm::vec2(width, capital * unit_) / 2.0F, capital * unit_, text, color);
    }
    void left(glm::vec2 left_middle, float capital, std::string_view text, const TextColor& color) {
        canvas_->write(at(left_middle) - glm::vec2(0.0F, capital * unit_ / 2.0F), capital * unit_, text,
                       color);
    }
    void right(glm::vec2 right_middle, float capital, std::string_view text, const TextColor& color) {
        left(right_middle - glm::vec2(text_width_px(text, capital * unit_) / unit_, 0.0F), capital, text,
             color);
    }
    void boxed(glm::vec2 middle, glm::vec2 half, float capital, std::string_view words,
               const TextColor& color) {
        fill(middle - half, middle + half, kBox);
        const glm::vec2 other(half.x, -half.y);
        line(middle - half, middle + other, color);
        line(middle + other, middle + half, color);
        line(middle + half, middle - other, color);
        line(middle - other, middle - half, color);
        text(middle, capital, words, color);
    }
    void circle(glm::vec2 middle, float radius, const TextColor& color) {
        canvas_->circle(at(middle), radius * unit_, 1.2F, color);
    }
    /// Along the edge of the display.
    void frame(const TextColor& color) {
        const glm::vec2 edge(half_width(), 50.0F);
        const float width = 1.0F / unit_;
        fill({-edge.x, -edge.y}, {edge.x, -edge.y + width}, color);
        fill({-edge.x, edge.y - width}, {edge.x, edge.y}, color);
        fill({-edge.x, -edge.y}, {-edge.x + width, edge.y}, color);
        fill({edge.x - width, -edge.y}, {edge.x, edge.y}, color);
    }
    /// One row of pixels after another: `split` gives the place across where the colour changes.
    template <typename Paint> void rows(float top, float bottom, Paint&& paint) {
        const float step = 1.0F / unit_;
        const int count = static_cast<int>(std::ceil((bottom - top) / step));
        for (int row = 0; row < count; ++row) {
            const float y = top + static_cast<float>(row) * step;
            paint(y, y + step);
        }
    }

private:
    glm::vec2 at(glm::vec2 point) const { return from_ + size_ / 2.0F + point * unit_; }
    static bool clip(glm::vec2& from, glm::vec2& to, glm::vec2 edge) {
        const glm::vec2 way = to - from;
        float first = 0.0F;
        float last = 1.0F;
        for (int axis = 0; axis < 2; ++axis) {
            for (const float side : {-1.0F, 1.0F}) {
                const float room = edge[axis] - side * from[axis];
                const float speed = side * way[axis];
                if (std::abs(speed) < 1e-6F) {
                    if (room < 0.0F) {
                        return false;
                    }
                } else if (speed > 0.0F) {
                    last = std::min(last, room / speed);
                } else {
                    first = std::max(first, room / speed);
                }
            }
        }
        if (first > last) {
            return false;
        }
        to = from + way * last;
        from += way * first;
        return true;
    }

    TextCanvas* canvas_;
    glm::vec2 from_;
    glm::vec2 size_;
    float unit_;
};

inline std::string heading_text(double heading_rad) {
    const long degrees = (std::lround(glm::degrees(heading_rad)) % 360 + 360) % 360;
    return std::format("{:03}", degrees == 0 ? 360 : degrees);
}

inline glm::vec2 on_rose(float radius, double angle_rad) {
    return radius * glm::vec2(std::sin(angle_rad), -std::cos(angle_rad));
}

/// The pages of glass_small_pages.cpp: those of displays not much larger than a matchbox, and the strip along
/// the top of a wide one.
void draw_small_page(Pen& pen, GlassPage page, const CockpitReadings& readings, double local_time_h);

} // namespace circuit::game

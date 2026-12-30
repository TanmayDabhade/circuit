#include "game/hud.h"

#include "game/text_canvas.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/common.hpp>
#include <string>
#include <utility>
#include <vector>

namespace circuit::game {
namespace {

constexpr TextColor kGlass{0.03F, 0.06F, 0.09F, 0.55F};
constexpr TextColor kLabel{0.55F, 0.85F, 0.92F, 1.0F};
constexpr TextColor kValue{0.95F, 0.97F, 1.0F, 1.0F};
constexpr TextColor kUrgentGlass{0.16F, 0.09F, 0.0F, 0.8F};
constexpr TextColor kUrgent{1.0F, 0.76F, 0.3F, 1.0F};

/// Labels on the left, values at the right edge of a line as wide as `widest`.
core::Image table(const std::vector<std::pair<std::string_view, std::string>>& rows, std::string_view widest,
                  float capital) {
    const float line = capital * 1.7F;
    const float margin = capital * 0.8F;
    const float right = margin + text_width_px(widest, capital);
    TextCanvas canvas(glm::uvec2(glm::ceil(
        glm::vec2(right + margin, 2.0F * margin + static_cast<float>(rows.size()) * line - 0.7F * capital))));
    canvas.fill({0.0F, 0.0F}, {canvas.image().width, canvas.image().height}, kGlass);
    float top = margin;
    for (const auto& [label, value] : rows) {
        canvas.write({margin, top}, capital, label, kLabel);
        canvas.write({right - text_width_px(value, capital), top}, capital, value, kValue);
        top += line;
    }
    return canvas.image();
}

} // namespace

float hud_capital_px(glm::uvec2 window_px) {
    return std::max(std::round(static_cast<float>(window_px.y) / 50.0F), 11.0F);
}

core::Image readout_image(const Instruments& now, glm::uvec2 window_px) {
    const auto whole = [](double value) { return std::format("{}", std::lround(value)); };
    // Room for five digits, so the picture keeps its size in flight.
    return table({{"GS kt", whole(now.speed_kt)},
                  {"ALT ft", whole(now.altitude_ft)},
                  {"HDG", std::format("{:03}", now.heading_deg == 0 ? 360 : now.heading_deg)}},
                 "ALT ft  00000", hud_capital_px(window_px));
}

core::Image statistics_image(const FrameStatistics::Summary& now, glm::uvec2 window_px) {
    return table({{"fps", std::format("{:.0f}", now.frames_per_second)},
                  {"mean ms", std::format("{:.1f}", now.mean_ms)},
                  {"worst ms", std::format("{:.1f}", now.worst_ms)}},
                 "worst ms  0000.0", hud_capital_px(window_px));
}

core::Image message_image(std::string_view message, bool urgent, glm::uvec2 window_px) {
    const float capital = hud_capital_px(window_px);
    const float line = capital * 1.8F;
    const float margin = capital * 0.9F;
    const std::vector<std::string> lines =
        wrapped(message, capital, static_cast<float>(window_px.x) / 2.0F - 2.0F * margin);
    float width = 0.0F;
    for (const std::string& text : lines) {
        width = std::max(width, text_width_px(text, capital));
    }
    TextCanvas canvas(glm::uvec2(glm::ceil(glm::vec2(
        width + 2.0F * margin, 2.0F * margin + static_cast<float>(lines.size()) * line - 0.8F * capital))));
    canvas.fill({0.0F, 0.0F}, {canvas.image().width, canvas.image().height}, urgent ? kUrgentGlass : kGlass);
    float top = margin;
    for (const std::string& text : lines) {
        canvas.write({margin + (width - text_width_px(text, capital)) / 2.0F, top}, capital, text,
                     urgent ? kUrgent : kValue);
        top += line;
    }
    return canvas.image();
}

} // namespace circuit::game

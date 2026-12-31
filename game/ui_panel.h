#pragma once

#include "engine/core/image.h"
#include "game/text_canvas.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::game {

/// A part of a screen as a list of what is on it. It costs next to nothing to make, so a screen describes
/// itself anew in every frame, and only a part that differs from the last frame is painted. Lengths are
/// pixels from the panel's top left. Zeros get their stroke.
struct UiPanel {
    struct Element {
        enum class Kind : std::uint8_t { kFill, kLine, kText, kPicture };
        Kind kind = Kind::kFill;
        glm::vec2 from{0.0F};
        glm::vec2 to{0.0F};
        float size = 0.0F; ///< Height of a capital, or width of a line.
        std::string text;
        TextColor color;
        std::shared_ptr<const core::Image> picture;

        bool operator==(const Element&) const = default;
    };
    glm::ivec2 left_top_px{0};
    glm::uvec2 size_px{1};
    std::vector<Element> elements;

    void fill(glm::vec2 from, glm::vec2 to, const TextColor& color);
    void line(glm::vec2 from, glm::vec2 to, float width, const TextColor& color);
    void text(glm::vec2 from, float capital, std::string_view text, const TextColor& color);
    void text_right(glm::vec2 right_top, float capital, std::string_view text, const TextColor& color);
    void text_centred(glm::vec2 middle, float capital, std::string_view text, const TextColor& color);
    void picture(glm::vec2 from, std::shared_ptr<const core::Image> image);

    bool operator==(const UiPanel&) const = default;
};

core::Image paint(const UiPanel& panel);

} // namespace circuit::game

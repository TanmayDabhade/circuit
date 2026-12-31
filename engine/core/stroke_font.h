#pragma once

#include <glm/vec2.hpp>
#include <string_view>
#include <vector>

namespace circuit::core {

/// A straight piece of a letter, in units of the height of capitals: x to the right from where the text
/// begins, y up from the baseline.
struct FontStroke {
    glm::vec2 from;
    glm::vec2 to;
};

/// How wide the lines are drawn.
inline constexpr float kFontStrokeWidth = 0.125F;

/// A zero with a stroke through it, as wide as the plain one: the character for text_strokes().
inline constexpr char kSlashedZero = '\x0e';

/// Letters that are lines of our own design: ASCII, with a box for anything else.
std::vector<FontStroke> text_strokes(std::string_view text);

/// From the left edge of the first letter to where the next one would start. All digits are equally wide.
float text_width(std::string_view text);

} // namespace circuit::core

#pragma once

#include "engine/core/image.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace circuit::game {

/// sRGB with alpha, each 0 to 1.
struct TextColor {
    float r = 1.0F;
    float g = 1.0F;
    float b = 1.0F;
    float a = 1.0F;

    bool operator==(const TextColor&) const = default;
};

/// Of the typeface of the menus.
enum class Weight : std::uint8_t { kRegular, kStrong };

/// A picture to write and draw on, transparent at first. Letters are sharp at every size: ASCII, with a
/// box or a question mark for anything else. Positions are pixels from the top left.
class TextCanvas {
public:
    explicit TextCanvas(glm::uvec2 size_px);
    /// Goes on with a picture that is there.
    static TextCanvas on(core::Image picture) {
        TextCanvas canvas(glm::uvec2(0));
        canvas.image_ = std::move(picture);
        return canvas;
    }

    void fill(glm::vec2 from_px, glm::vec2 to_px, const TextColor& color);
    /// The same with round corners.
    void fill_round(glm::vec2 from_px, glm::vec2 to_px, float radius_px, const TextColor& color);
    /// Straight, with round ends.
    void line(glm::vec2 from_px, glm::vec2 to_px, float width_px, const TextColor& color);
    /// In lines of our own design, as the displays of a cockpit do.
    /// `left_top_px` is the corner of the capitals, which are `capital_px` high. Descenders reach a third of
    /// that below them.
    void write(glm::vec2 left_top_px, float capital_px, std::string_view text, const TextColor& color);

    /// In the typeface of the menus, with the same meaning of `left_top_px` and `capital_px`.
    void print(glm::vec2 left_top_px, float capital_px, std::string_view text, const TextColor& color,
               Weight weight = Weight::kRegular);
    /// Any shape whose outline does not cross itself. For a convex one polygon() is a little sharper.
    void shape(std::span<const glm::vec2> corners_px, const TextColor& color);

    /// A convex shape with its corners in either order.
    void polygon(std::span<const glm::vec2> corners_px, const TextColor& color);
    /// The line of a circle, and a filled one.
    void circle(glm::vec2 centre_px, float radius_px, float width_px, const TextColor& color);
    void disc(glm::vec2 centre_px, float radius_px, const TextColor& color);
    /// Another picture in place of what is there. It must fit.
    void copy(const core::Image& picture, glm::ivec2 left_top_px);
    /// Every pixel from a function of its centre, opaque.
    template <typename ColorOf> void paint(ColorOf&& color_of) {
        for (std::uint32_t y = 0; y < image_.height; ++y) {
            for (std::uint32_t x = 0; x < image_.width; ++x) {
                set(x, y, color_of(glm::vec2(x, y) + 0.5F));
            }
        }
    }

    const core::Image& image() const { return image_; }

private:
    void set(std::uint32_t x, std::uint32_t y, const TextColor& color);
    void blend(int x, int y, const TextColor& color, float coverage);

    core::Image image_;
};

/// The part of a straight line within a circle around (0, 0), if there is any.
std::optional<std::pair<glm::vec2, glm::vec2>> inside_circle(glm::vec2 from, glm::vec2 to, float radius);

/// From the left edge of the first letter to where the next one would start. All digits are equally wide.
float text_width_px(std::string_view text, float capital_px);

/// Breaks at spaces so that no line is wider than `width_px`, unless a single word is.
std::vector<std::string> wrapped(std::string_view text, float capital_px, float width_px);

/// The same two for print().
float print_width_px(std::string_view text, float capital_px, Weight weight = Weight::kRegular);
std::vector<std::string> wrapped_print(std::string_view text, float capital_px, float width_px,
                                       Weight weight = Weight::kRegular);

} // namespace circuit::game

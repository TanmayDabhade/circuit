#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace circuit::game {

/// The letters of the menus as outlines, in thousandths of the letter size, up is positive. A capital is 700
/// high. Made by tools/make_typeface.py.
struct OutlinePoint {
    std::int16_t x;
    std::int16_t y;
    std::uint8_t kind; ///< 0 begins a contour, 1 ends a line or a curve, 2 pulls the curve to the next point.
};
struct GlyphOutline {
    std::uint16_t advance;
    std::uint16_t first;
    std::uint16_t count;
};
inline constexpr float kCapitalUnits = 700.0F;
inline constexpr char kFirstGlyph = ' ';
inline constexpr std::size_t kGlyphs = 95;

extern const std::array<GlyphOutline, kGlyphs> kRegularGlyphs;
extern const std::array<GlyphOutline, kGlyphs> kStrongGlyphs;
extern const std::span<const OutlinePoint> kRegularPoints;
extern const std::span<const OutlinePoint> kStrongPoints;

} // namespace circuit::game

#pragma once

#include "game/solid_builder.h"

#include <cmath>
#include <cstdint>

namespace circuit::game {

// Linear colours, estimated from photographs.
inline constexpr Paint kPanelGray{0.108, 0.116, 0.122, 0.0};
inline constexpr Paint kLightGray{0.30, 0.31, 0.32, 0.0};
inline constexpr Paint kDarkGray{0.055, 0.056, 0.058, 0.0, Finish::kPolymer};
inline constexpr Paint kKnobGray{0.17, 0.175, 0.18, 0.0, Finish::kPolymer};
inline constexpr Paint kSeatGray{0.060, 0.063, 0.066, 0.0};
inline constexpr Paint kBlack{0.012, 0.012, 0.013, 0.0, Finish::kPolymer};
inline constexpr Paint kPlateBlack{0.028, 0.028, 0.029, 0.0};
inline constexpr Paint kGlareshield{0.022, 0.022, 0.022, 0.0, Finish::kPolymer};
inline constexpr Paint kDarkMetal{0.03, 0.03, 0.032, 0.0};
inline constexpr Paint kMetal{0.38, 0.39, 0.40, 0.0, Finish::kMetal};
inline constexpr Paint kRubber{0.02, 0.02, 0.02, 0.0, Finish::kRubber};
inline constexpr Paint kCushion{0.040, 0.041, 0.040, 0.0, Finish::kFleece};
inline constexpr Paint kStrap{0.085, 0.092, 0.070, 0.0, Finish::kCloth};
inline constexpr Paint kHose{0.06, 0.07, 0.045, 0.0, Finish::kCloth};
inline constexpr Paint kYellow{0.75, 0.45, 0.02, 0.0};
inline constexpr Paint kRed{0.55, 0.02, 0.015, 0.0};
/// Covers over switches: paler than a lamp, as they are moulded.
inline constexpr Paint kCoverRed{0.62, 0.030, 0.022, 0.0, Finish::kPolymer};
inline constexpr Paint kWhite{0.80, 0.80, 0.78, 0.0};
inline constexpr Paint kLettering{0.78, 0.80, 0.78, kLetteringGlow, Finish::kFlat};

/// From 0xRRGGBB in sRGB.
inline Paint paint_from(std::uint32_t rgb, double glow = 0.0) {
    const auto linear = [&](unsigned shift) {
        const double value = static_cast<double>((rgb >> shift) & 0xFFU) / 255.0;
        return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    return {linear(16), linear(8), linear(0), glow, glow > 0.5 ? Finish::kGloss : Finish::kPolymer};
}

/// Painted metal instead of something moulded.
inline Paint painted_sheet(std::uint32_t rgb) {
    Paint paint = paint_from(rgb);
    paint.finish = Finish::kPaint;
    return paint;
}

/// The same colour with less light.
inline Paint dimmed(Paint paint, double factor) {
    paint.r *= factor;
    paint.g *= factor;
    paint.b *= factor;
    return paint;
}

} // namespace circuit::game

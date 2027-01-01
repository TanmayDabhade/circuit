#pragma once

#include "game/text_canvas.h"

/// The colours of every menu and message. Shades of slate carry the layout, and white what can be read or is
/// chosen. Other colours mean something: green is ready, amber needs attention, red is forbidden or lost, and
/// blue and red belong to the two teams.
namespace circuit::game::theme {

inline constexpr TextColor kBackground{0.039F, 0.047F, 0.059F, 1.0F};
inline constexpr TextColor kPanel{0.071F, 0.083F, 0.102F, 1.0F};
inline constexpr TextColor kGlass{0.047F, 0.057F, 0.072F, 0.86F};   ///< Over a picture.
inline constexpr TextColor kOverlay{0.030F, 0.040F, 0.052F, 0.66F}; ///< Over the world in flight.
inline constexpr TextColor kField{0.115F, 0.135F, 0.163F, 1.0F};    ///< What can be pressed or written into.
inline constexpr TextColor kFocus{0.185F, 0.222F, 0.268F, 1.0F};    ///< The same under the pointer.
inline constexpr TextColor kRule{0.150F, 0.175F, 0.208F, 1.0F};
inline constexpr TextColor kText{0.930F, 0.945F, 0.960F, 1.0F};
inline constexpr TextColor kQuiet{0.600F, 0.650F, 0.705F, 1.0F};
inline constexpr TextColor kInk{0.045F, 0.060F, 0.070F, 1.0F}; ///< On white and on green.
inline constexpr TextColor kGo{0.290F, 0.820F, 0.500F, 1.0F};
inline constexpr TextColor kGoFocus{0.420F, 0.930F, 0.620F, 1.0F};
inline constexpr TextColor kAmber{1.000F, 0.770F, 0.330F, 1.0F};
inline constexpr TextColor kRed{1.000F, 0.450F, 0.400F, 1.0F};

} // namespace circuit::game::theme

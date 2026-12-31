#include "game/visor.h"

#include <algorithm>

namespace circuit::game {
namespace {

/// A neutral grey visor lets 12 to 18 % of the light through (MIL-DTL-43511, class 2, as a search showed it;
/// the document could not be opened). Eyes get used to it and the screen has less range than they, so the
/// picture is darkened less.
constexpr double kTintedTransmission = 0.4;
constexpr double kMoveTimeS = 0.3; ///< From up to down. Estimated.

} // namespace

void Visor::update(bool tinted, bool in_cockpit, double elapsed_s) {
    hides_canopy_ = down_ && in_cockpit;
    if (!in_cockpit) {
        transmission_ = 1.0; // Another camera, not the pilot's eyes.
        return;
    }
    const double target = down_ && tinted ? kTintedTransmission : 1.0;
    const double step = (1.0 - kTintedTransmission) * elapsed_s / kMoveTimeS;
    transmission_ += std::clamp(target - transmission_, -step, step);
}

} // namespace circuit::game

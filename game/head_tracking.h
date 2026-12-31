#pragma once

#include <glm/gtc/quaternion.hpp>
#include <optional>

namespace circuit::game {

/// Turns the attitude of the player's head into that of the pilot's.
///
/// The screen stays in front of the player, who can turn only some 30 degrees and still see it. A gain above
/// 1 lets that reach the wing tips. It grows with the distance from the middle, and trembling is held back,
/// so that instruments can be read. What the player looked at when tracking began, or at recenter(), is
/// ahead.
class HeadTracking {
public:
    /// Zero ahead and upright.
    struct Turn {
        double right_rad = 0.0;
        double up_rad = 0.0;
        double tilt_right_rad = 0.0;
    };

    /// `attitude`: +y up with any heading, from a head with x right, y up, -z ahead; nothing while there is
    /// no sample, and then the pilot's head goes back to the middle. Call once per frame.
    void update(const std::optional<glm::dquat>& attitude, double gain, double elapsed_s);
    void recenter();

    const Turn& turn() const { return turn_; }

private:
    std::optional<glm::dquat> latest_;
    std::optional<glm::dquat> ahead_;
    Turn steady_; ///< The player's, without the trembling.
    Turn turn_;
};

} // namespace circuit::game

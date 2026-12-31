#pragma once

namespace circuit::game {

/// The visor on the pilot's helmet. Down, it takes the reflections and the tint of the canopy out of the
/// view, which no real visor does so completely; a tinted one darkens the view as well. It matters only in
/// the cockpit.
class Visor {
public:
    void toggle() { down_ = !down_; }
    bool is_down() const { return down_; }

    /// Once per drawn frame. `tinted` is the kind that the player chose before the flight.
    void update(bool tinted, bool in_cockpit, double elapsed_s);

    bool hides_canopy() const { return hides_canopy_; }
    /// Share of the light that reaches the pilot's eyes.
    double transmission() const { return transmission_; }

private:
    bool down_ = true;
    bool hides_canopy_ = false;
    double transmission_ = 1.0;
};

} // namespace circuit::game

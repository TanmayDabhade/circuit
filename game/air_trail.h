#pragma once

#include "engine/rendering/effect_mesh.h"
#include "simulation/geodesy.h"

#include <cstddef>
#include <deque>
#include <glm/vec3.hpp>

namespace circuit::game {

/// How a trail spreads and fades.
struct TrailLook {
    double life_s = 1.0;
    double spacing_m = 10.0;    ///< Between the places that are kept.
    double radius_m = 0.1;      ///< When new, where the density has fallen to 1/e.
    double spread_m_sqrt_s = 0; ///< Growth of the radius with the square root of time.
    double depth = 1.0;         ///< Optical depth across its middle when new.
    double appears_s = 0.0;     ///< Until it has formed.
    double ragged = 1.0;        ///< 0 is smooth, 1 is billows.
    glm::vec3 tint{1.0F};
};

inline constexpr TrailLook kVortexLook{2.0, 6.0, 0.05, 0.10, 0.9, 0.0, 0.5};
inline constexpr TrailLook kContrailLook{90.0, 40.0, 0.7, 1.0, 2.6, 0.25, 0.8};
inline constexpr TrailLook kSmokeLook{25.0, 12.0, 0.22, 0.55, 4.0, 0.0, 1.0, {0.93F, 0.92F, 0.90F}};

/// Mist or smoke that stays in the air where something flew. Places are kept in ECEF, so it is not moved when
/// the render frame is.
class Trail {
public:
    explicit Trail(const TrailLook& look) : look_(look) {}

    /// Leads the trail to where its source is now. `strength` is 0 to 1; at 0 there is a gap. A source that
    /// jumps, as at a new start, begins a new trail.
    void extend(double now_s, const glm::dvec3& ecef_m, double strength);
    /// The source is gone. What it left stays for its time.
    void end();
    /// Forgets what has faded. extend() does so too.
    void age(double now_s);
    /// Adds what is left of it to `mesh`, for shaders/trail.mat.
    void draw(double now_s, const simulation::LocalFrame& frame, rendering::EffectMesh& mesh) const;
    bool empty() const { return places_.empty(); }
    std::size_t size() const { return places_.size(); }
    void clear() { places_.clear(); }

private:
    struct Place {
        glm::dvec3 ecef_m{0.0};
        double born_s = 0.0;
        double strength = 0.0;
        double along_m = 0.0; ///< From the first place, so that the pattern stays where it is.
    };
    TrailLook look_;
    std::deque<Place> places_; ///< The last moves with the source until it is far enough from the one before.
};

} // namespace circuit::game

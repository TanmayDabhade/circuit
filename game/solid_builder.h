#pragma once

#include "engine/core/mesh_data.h"
#include "world/paint_mesh.h"

#include <array>
#include <cstdint>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <span>
#include <string_view>
#include <vector>

namespace circuit::game {

/// What a surface is made of. shaders/cockpit.mat gives each its grain, its shine and its wear.
enum class Finish : std::uint8_t {
    kPaint,   ///< Wrinkled paint on sheet metal, worn to the metal at the edges.
    kPolymer, ///< Moulded grips and knobs.
    kRubber,
    kMetal, ///< Bare, brushed.
    kCloth, ///< Woven: straps and cushions.
    kFleece,
    kGloss, ///< Lamps, lenses and polished things.
    kFlat,  ///< Lettering: no grain.
};

/// A linear colour, its glow at night (world::Paint) and its finish.
struct Paint {
    double r = 1.0;
    double g = 1.0;
    double b = 1.0;
    double glow = 0.0;
    Finish finish = Finish::kPaint;
};

/// Light that a surface gives itself, for Paint::glow and shaders/cockpit.mat. Lettering is seen in the dark
/// only; a lamp also by day.
inline constexpr double kLetteringGlow = 0.45;
inline constexpr double kLampGlow = 1.0;

/// Added to the finish of what casts no shadow.
inline constexpr int kNoShadow = 16;

/// Puts solid shapes into one mesh. Lengths are metres in the frame that `mesh_from_part` places. Of the
/// texture coordinates, x holds the finish and y the share of the sky's light that arrives: 1 until
/// cockpit_light.h works it out.
class SolidBuilder {
public:
    explicit SolidBuilder(const glm::dmat4& mesh_from_part = glm::dmat4(1.0)) : place_(mesh_from_part) {}

    /// The frame of what is added next.
    void set_frame(const glm::dmat4& mesh_from_part) { place_ = mesh_from_part; }
    const glm::dmat4& frame() const { return place_; }

    /// A closed skin through rings of equally many points, smooth in both directions, with flat ends.
    void skin(const std::vector<std::vector<glm::dvec3>>& rings, const Paint& paint, bool closed = true,
              bool capped = true);
    /// A surface of revolution about the z axis. Points are (radius, z) and edges stay sharp.
    void turned(std::span<const glm::dvec2> profile, const Paint& paint, int segments = 20);
    /// A smooth body through these sections, with `steps` rings between two of them.
    struct Section {
        glm::dvec3 center;
        glm::dvec3 half_x;
        glm::dvec3 half_y;
        double squareness = 2.0;
    };
    void loft(const std::vector<Section>& sections, const Paint& paint, int steps = 5, int points = 32);
    void cylinder(const glm::dvec2& center, double z0, double z1, double radius0, double radius1,
                  const Paint& paint, int segments = 20);
    /// A round rod.
    void rod(const std::vector<glm::dvec3>& path, double radius, const Paint& paint, int segments = 8);
    /// For all that is added from now on.
    void set_casts_shadow(bool casts) { casts_shadow_ = casts; }

    /// Edges are rounded a little, as on anything made.
    void box(const glm::dvec3& low, const glm::dvec3& high, const Paint& paint);
    /// A flat plate with this outline, counter-clockwise, from z0 up to z1.
    void plate(const std::vector<glm::dvec2>& outline, double z0, double z1, const Paint& paint);
    /// Faces +z.
    void face(const std::array<glm::dvec3, 4>& corners, const Paint& paint);
    void line(const glm::dvec2& from, const glm::dvec2& to, double z, double width, const Paint& paint);
    /// Centred. `turn_rad` is counter-clockwise.
    void text(const glm::dvec2& center, double z, double capital, std::string_view text, const Paint& paint,
              double turn_rad = 0.0);

    core::MeshData take() { return std::move(mesh_); }
    core::MeshData& mesh() { return mesh_; }

private:
    glm::dvec3 placed(const glm::dvec3& point) const { return glm::dvec3(place_ * glm::dvec4(point, 1.0)); }

    /// Writes what all vertices from this one on are made of.
    void finish_from(std::size_t first_vertex, const Paint& paint);

    glm::dmat4 place_;
    bool casts_shadow_ = true;
    core::MeshData mesh_;
};

/// Points around an ellipse, or with a `squareness` above 2 a rounded rectangle, at `center`.
std::vector<glm::dvec3> ring(const glm::dvec3& center, const glm::dvec3& half_x, const glm::dvec3& half_y,
                             double squareness = 2.0, int points = 20);

} // namespace circuit::game

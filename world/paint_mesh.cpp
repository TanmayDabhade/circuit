#include "world/paint_mesh.h"

#include "engine/core/stroke_font.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>

namespace circuit::world {

void add_face(core::MeshData& mesh, const std::array<glm::dvec3, 4>& corners, const Paint& paint) {
    const auto first = static_cast<std::uint32_t>(mesh.positions.size());
    const glm::dvec3 normal = glm::normalize(glm::cross(corners[1] - corners[0], corners[3] - corners[0]));
    const auto byte = [](double value) {
        return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0, 1.0) * 255.0));
    };
    for (const glm::dvec3& corner : corners) {
        mesh.positions.emplace_back(corner);
        mesh.normals.emplace_back(normal);
        mesh.uvs.emplace_back(glm::dot(corner - corners[0], glm::normalize(corners[1] - corners[0])),
                              glm::dot(corner - corners[0], glm::normalize(corners[3] - corners[0])));
        mesh.colors.emplace_back(byte(paint.r), byte(paint.g), byte(paint.b), byte(paint.glow));
    }
    for (const std::uint32_t index : {0U, 1U, 2U, 0U, 2U, 3U}) {
        mesh.indices.push_back(first + index);
    }
}

void add_box(core::MeshData& mesh, const glm::dvec3& corner, const glm::dvec3& right, const glm::dvec3& up,
             const glm::dvec3& back, const Paint& paint) {
    const glm::dvec3 far = corner + right + back;
    add_face(mesh, {corner, corner + right, corner + right + up, corner + up}, paint);
    add_face(mesh, {far, far - right, far - right + up, far + up}, paint);
    add_face(mesh, {corner + right, far, far + up, corner + right + up}, paint);
    add_face(mesh, {corner + back, corner, corner + up, corner + back + up}, paint);
    add_face(mesh, {corner + up, corner + right + up, far + up, corner + back + up}, paint);
}

void add_line(core::MeshData& mesh, const glm::dvec3& from, const glm::dvec3& to, const glm::dvec3& front,
              double width_m, const Paint& paint) {
    glm::dvec3 along = to - from;
    if (glm::length(along) < 1e-6) { // A dot. Any direction in the plane will do.
        along = glm::cross(front, std::abs(front.x) < 0.7 ? glm::dvec3(1, 0, 0) : glm::dvec3(0, 1, 0));
    }
    along = glm::normalize(along) * (width_m / 2.0);
    const glm::dvec3 left = glm::cross(front, along);
    add_face(mesh, {from - along - left, to + along - left, to + along + left, from - along + left}, paint);
}

void add_text(core::MeshData& mesh, const glm::dvec3& corner, const glm::dvec3& right, const glm::dvec3& up,
              std::string_view text, double capital_m, const Paint& paint) {
    const glm::dvec3 front = glm::cross(right, up);
    const auto place = [&](const glm::vec2& point) {
        return corner +
               (right * static_cast<double>(point.x) + up * static_cast<double>(point.y)) * capital_m;
    };
    for (const core::FontStroke& stroke : core::text_strokes(text)) {
        add_line(mesh, place(stroke.from), place(stroke.to), front, core::kFontStrokeWidth * capital_m,
                 paint);
    }
}

} // namespace circuit::world

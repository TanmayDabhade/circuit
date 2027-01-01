#include "world/airport_buildings.h"

#include "engine/core/stroke_font.h"
#include "world/paint_mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>
#include <string>

namespace circuit::world {
namespace {

// docs/reference/WORLD_GENERATION.md, "Airfields".
constexpr double kFrontM = 355.0; ///< From the runway's centreline.
constexpr double kHangarWidthM = 60.0;
constexpr double kHangarDepthM = 50.0;
constexpr double kHangarHeightM = 14.0;
constexpr double kHangarSpacingM = 80.0;
constexpr double kTowerM = 12.0;
constexpr double kTowerHeightM = 28.0;
constexpr int kStandsPerHangar = 4;

// Linear colours; the last number is how much light the surface gives itself at night.
constexpr Paint kWall{0.42, 0.45, 0.47};
constexpr Paint kRoof{0.20, 0.23, 0.26};
constexpr Paint kDoor{0.26, 0.32, 0.38};
constexpr Paint kSeam{0.08, 0.10, 0.12};
constexpr Paint kLitStrip{0.95, 0.85, 0.65, 0.8};
constexpr Paint kWindow{0.85, 0.75, 0.50, 0.35};
constexpr Paint kConcrete{0.50, 0.49, 0.46};
constexpr Paint kGlass{0.10, 0.16, 0.17, 0.5};
constexpr Paint kNumber{0.85, 0.85, 0.82};

/// Builds in the axes of one building: `x` from the front's left corner to its right, `y` up, `z` from the
/// front to the back.
class Builder {
public:
    Builder(core::MeshData& mesh, const Building& building) : mesh_(mesh) {
        // The front faces the runway, so whoever looks at it looks away from the runway.
        const double side = building.from_m.x > 0.0 ? 1.0 : -1.0;
        const double front = side > 0.0 ? building.from_m.x : building.to_m.x;
        const double left = side > 0.0 ? building.to_m.y : building.from_m.y;
        back_ = {side, 0.0, 0.0};
        right_ = {0.0, 0.0, side}; // -z is along the runway.
        origin_ = {front, 0.0, -left};
        size_ = building.to_m - building.from_m;
    }

    double width_m() const { return size_.y; }
    double depth_m() const { return size_.x; }

    glm::dvec3 at(double x, double y, double z) const { return origin_ + right_ * x + kUp * y + back_ * z; }

    void box(const glm::dvec3& from, const glm::dvec3& to, const Paint& paint) {
        const glm::dvec3 size = to - from;
        add_box(mesh_, at(from.x, from.y, from.z), right_ * size.x, kUp * size.y, back_ * size.z, paint);
    }

    /// Counter-clockwise for whoever looks at it from outside.
    void face(const std::array<glm::dvec3, 4>& corners, const Paint& paint) {
        std::array<glm::dvec3, 4> placed{};
        std::ranges::transform(corners, placed.begin(),
                               [this](const glm::dvec3& corner) { return at(corner.x, corner.y, corner.z); });
        add_face(mesh_, placed, paint);
    }

    /// On the front, `raised_m` before it.
    void front(double x0, double x1, double y0, double y1, double raised_m, const Paint& paint) {
        face({{{x0, y0, -raised_m}, {x1, y0, -raised_m}, {x1, y1, -raised_m}, {x0, y1, -raised_m}}}, paint);
    }

    void text(double centre_x, double y, std::string_view text, double capital_m, const Paint& paint) {
        const double width = core::text_width(text) * capital_m;
        add_text(mesh_, at(centre_x - width / 2.0, y, -0.06), right_, kUp, text, capital_m, paint);
    }

private:
    static constexpr glm::dvec3 kUp{0.0, 1.0, 0.0};
    core::MeshData& mesh_;
    glm::dvec3 origin_{0.0};
    glm::dvec3 right_{0.0};
    glm::dvec3 back_{0.0};
    glm::dvec2 size_{0.0};
};

void add_hangar(core::MeshData& mesh, const Building& building, int number) {
    Builder build(mesh, building);
    const double width = build.width_m();
    const double depth = build.depth_m();
    const double top = building.height_m;
    const double eaves = top - 3.0;
    const double middle = width / 2.0;

    // A front and a back with a gable, two long walls, and two slopes.
    for (const double left : {0.0, middle}) {
        const double y0 = left > 0.0 ? top : eaves;
        const double y1 = left > 0.0 ? eaves : top;
        const double right = left + middle;
        build.face({{{left, 0, 0}, {right, 0, 0}, {right, y1, 0}, {left, y0, 0}}}, kWall);
        build.face({{{right, 0, depth}, {left, 0, depth}, {left, y0, depth}, {right, y1, depth}}}, kWall);
        build.face({{{left, y0, 0}, {right, y1, 0}, {right, y1, depth}, {left, y0, depth}}}, kRoof);
    }
    build.face({{{0, 0, depth}, {0, 0, 0}, {0, eaves, 0}, {0, eaves, depth}}}, kWall);
    build.face({{{width, 0, 0}, {width, 0, depth}, {width, eaves, depth}, {width, eaves, 0}}}, kWall);

    // Sliding doors in six leaves, light above them, and the number in the gable.
    const double door_width = width - 12.0;
    const double door_height = eaves - 2.5;
    build.front(6.0, 6.0 + door_width, 0.0, door_height, 0.03, kDoor);
    for (int leaf = 0; leaf <= 6; ++leaf) {
        const double x = 6.0 + door_width * leaf / 6.0;
        build.front(x - 0.12, x + 0.12, 0.0, door_height, 0.06, kSeam);
    }
    build.front(6.0, 6.0 + door_width, door_height + 0.4, door_height + 0.8, 0.06, kLitStrip);
    build.text(middle, eaves - 0.8, std::to_string(number), 2.4, kNumber);
    // Windows high in the long walls.
    for (int i = 0; i < 6; ++i) {
        const double z = (depth - 44.0) / 2.0 + 8.0 * i;
        build.face({{{-0.03, eaves - 2.5, z + 4.0},
                     {-0.03, eaves - 2.5, z},
                     {-0.03, eaves - 1.3, z},
                     {-0.03, eaves - 1.3, z + 4.0}}},
                   kWindow);
        build.face({{{width + 0.03, eaves - 2.5, z},
                     {width + 0.03, eaves - 2.5, z + 4.0},
                     {width + 0.03, eaves - 1.3, z + 4.0},
                     {width + 0.03, eaves - 1.3, z}}},
                   kWindow);
    }
}

void add_tower(core::MeshData& mesh, const Building& building) {
    Builder build(mesh, building);
    const double width = build.width_m();
    const double depth = build.depth_m();
    const double top = building.height_m;
    constexpr double kShaftInset = 2.5;
    const double floor = top - 7.0;
    build.box({kShaftInset, 0.0, kShaftInset}, {width - kShaftInset, floor, depth - kShaftInset}, kConcrete);
    for (int storey = 1; storey < static_cast<int>(floor / 4.0); ++storey) {
        const double y = 4.0 * storey;
        const double z = kShaftInset - 0.03;
        build.face({{{width / 2 - 0.8, y, z},
                     {width / 2 + 0.8, y, z},
                     {width / 2 + 0.8, y + 1.4, z},
                     {width / 2 - 0.8, y + 1.4, z}}},
                   kWindow);
    }
    // The floor of the cab with a parapet, glass all round, and the roof. The underside of the floor shows.
    build.face({{{0, floor, depth}, {width, floor, depth}, {width, floor, 0}, {0, floor, 0}}}, kConcrete);
    build.box({0.0, floor, 0.0}, {width, floor + 1.8, depth}, kConcrete);
    build.box({0.6, floor + 1.8, 0.6}, {width - 0.6, top - 1.0, depth - 0.6}, kGlass);
    for (int i = 0; i <= 4; ++i) {
        // Posts on all four sides.
        const double at = 0.55 + (width - 1.1) * i / 4.0;
        for (const double z : {0.55, depth - 0.55}) {
            build.box({at - 0.1, floor + 1.8, z - 0.1}, {at + 0.1, top - 1.0, z + 0.1}, kRoof);
            build.box({z - 0.1, floor + 1.8, at - 0.1}, {z + 0.1, top - 1.0, at + 0.1}, kRoof);
        }
    }
    build.face({{{0, top - 1, depth}, {width, top - 1, depth}, {width, top - 1, 0}, {0, top - 1, 0}}}, kRoof);
    build.box({0.0, top - 1.0, 0.0}, {width, top, depth}, kRoof);
}

} // namespace

std::vector<Building> airport_buildings(const Airfield& airfield) {
    std::vector<Building> buildings;
    const double side = airfield.apron_side;
    const auto add = [&](Building::Kind kind, double middle_m, double width_m, double depth_m,
                         double height_m) {
        const double a = side * kFrontM;
        const double b = side * (kFrontM + depth_m);
        buildings.push_back({kind,
                             {std::min(a, b), middle_m - width_m / 2.0},
                             {std::max(a, b), middle_m + width_m / 2.0},
                             height_m});
    };
    const int hangars = (airfield.stands + kStandsPerHangar - 1) / kStandsPerHangar;
    for (int i = 0; i < hangars; ++i) {
        add(Building::Kind::kHangar, (i - (hangars - 1) / 2.0) * kHangarSpacingM, kHangarWidthM,
            kHangarDepthM, kHangarHeightM);
    }
    // Where the next hangar would begin.
    add(Building::Kind::kTower, (hangars + 1) / 2.0 * kHangarSpacingM - kHangarWidthM / 2.0 + kTowerM / 2.0,
        kTowerM, kTowerM, kTowerHeightM);
    const double end = airfield.stands * 22.5 + 36;
    add(Building::Kind::kWorkshop, -end, 50, 33, 10);
    add(Building::Kind::kOperations, end, 44, 21, 9);
    add(Building::Kind::kShed, -end + 46, 16, 14, 5);
    if (airfield.stands >= 12)
        add(Building::Kind::kShed, end - 48, 22, 14, 5);
    return buildings;
}

void add_buildings(core::MeshData& mesh, const std::vector<Building>& buildings) {
    int hangar = 0;
    for (const Building& building : buildings) {
        if (building.kind == Building::Kind::kHangar) {
            add_hangar(mesh, building, ++hangar);
        } else if (building.kind == Building::Kind::kTower) {
            add_tower(mesh, building);
        } else {
            Builder b(mesh, building);
            const double w = b.width_m(), d = b.depth_m(), h = building.height_m;
            b.box({0, 0, 0}, {w, h - .45, d}, kWall);
            b.box({0, h - .45, 0}, {w, h, d}, kRoof);
            if (building.kind == Building::Kind::kOperations) {
                for (double floor : {1.5, 5.0})
                    for (double x = 2; x < w - 3; x += 4)
                        b.front(x, x + 2.8, floor, floor + 1.8, .03, kGlass);
                b.text(w / 2, h - 1.8, "BASE OPS", 1., kNumber);
            } else {
                const int doors = building.kind == Building::Kind::kWorkshop ? 3 : 1;
                for (int i = 0; i < doors; ++i) {
                    const double x = w * (i + .5) / doors;
                    b.front(x - 6, x + 6, 0, h - 2, .03, kDoor);
                    for (double y = 1; y < h - 2; y += 1)
                        b.front(x - 6, x + 6, y, y + .06, .05, kSeam);
                    b.front(x - 4, x + 4, h - 1.9, h - 1.7, .05, kLitStrip);
                }
                if (doors > 1)
                    b.text(w / 2, h - 1.55, "MAINTENANCE", .9, kNumber);
            }
        }
    }
}

} // namespace circuit::world

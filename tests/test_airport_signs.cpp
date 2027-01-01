#include "engine/core/stroke_font.h"
#include "world/airport_signs.h"
#include "world/paint_mesh.h"

#include <algorithm>
#include <catch_amalgamated.hpp>
#include <cmath>
#include <filesystem>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <map>
#include <string>
#include <vector>

using namespace circuit;
using Catch::Matchers::WithinAbs;
using world::AirportSign;
using world::FieldPositionM;
using world::Pavement;
using Arrow = world::SignPanel::Arrow;
using Panel = world::SignPanel::Kind;

namespace {

const world::TerrainFunction& terrain() {
    static const world::TerrainFunction loaded =
        world::TerrainFunction::load(std::filesystem::path(CIRCUIT_SOURCE_DIR) / "assets/world").value();
    return loaded;
}

FieldPositionM forward_of(const AirportSign& sign) {
    return {std::sin(sign.heading_rad), std::cos(sign.heading_rad)};
}
FieldPositionM right_of(const AirportSign& sign) {
    return {std::cos(sign.heading_rad), -std::sin(sign.heading_rad)};
}

double distance_m(const FieldPositionM& place, const Pavement& pavement) {
    return glm::distance(place, glm::clamp(place, pavement.from_m, pavement.to_m));
}

/// "stop 09-27, here B" and so on, from left to right.
std::string text_of(const AirportSign& sign) {
    std::string result;
    for (const auto& panel : sign.panels) {
        result += panel.kind == Panel::kMandatory ? "!" : panel.kind == Panel::kLocation ? "=" : "";
        result += (panel.arrow == Arrow::kLeft ? "<" : "") + panel.text;
        result += std::string(panel.arrow == Arrow::kRight ? ">" : "") + " ";
    }
    return result;
}

} // namespace

TEST_CASE("Signs stand clear of all pavement, at the published distances", "[world][signs]") {
    for (const world::Airfield& airfield : terrain().airfields()) {
        CAPTURE(airfield.ident);
        const auto layout = world::airport_layout(airfield);
        const auto signs = world::airport_signs(airfield, layout);
        for (const AirportSign& sign : signs) {
            CAPTURE(text_of(sign), sign.position_m.x, sign.position_m.y);
            double nearest_taxiway = 1e9;
            double nearest_runway = 1e9;
            for (const double end : {-0.5, 0.5}) {
                const FieldPositionM place = sign.position_m + right_of(sign) * (end * sign.width_m());
                for (const Pavement& pavement : layout.pavements) {
                    double& nearest =
                        pavement.kind == Pavement::Kind::kRunway ? nearest_runway : nearest_taxiway;
                    nearest = std::min(nearest, distance_m(place, pavement));
                }
            }
            // EASA CS ADR-DSN, table N-1.
            CHECK(nearest_runway >= 8.0);
            CHECK(nearest_taxiway >= 11.0);
            CHECK((nearest_runway <= 15.0 || nearest_taxiway <= 21.0));
        }
        for (std::size_t i = 0; i < signs.size(); ++i) {
            for (std::size_t k = i + 1; k < signs.size(); ++k) {
                CHECK(glm::distance(signs[i].position_m, signs[k].position_m) >
                      (signs[i].width_m() + signs[k].width_m()) / 2.0);
            }
        }
    }
}

TEST_CASE("Every holding position names its runway on both sides", "[world][signs]") {
    for (const world::Airfield& airfield : terrain().airfields()) {
        CAPTURE(airfield.ident);
        const auto layout = world::airport_layout(airfield);
        const auto signs = world::airport_signs(airfield, layout);
        for (const world::TaxiNode& hold : layout.nodes) {
            if (hold.kind != world::TaxiNode::Kind::kHold) {
                continue;
            }
            int left = 0;
            int right = 0;
            for (const AirportSign& sign : signs) {
                const FieldPositionM offset = sign.position_m - hold.position_m;
                if (sign.panels.size() != 2 || glm::length(offset) > 40.0 || std::abs(offset.x) > 0.1) {
                    continue;
                }
                CHECK(forward_of(sign).x * hold.position_m.x < 0.0); // Read on the way to the runway.
                const bool on_right = glm::dot(offset, right_of(sign)) > 0.0;
                ++(on_right ? right : left);
                // The order to stop is next to the taxiway.
                CHECK(sign.panels[on_right ? 0 : 1].kind == Panel::kMandatory);
                CHECK(sign.panels[on_right ? 1 : 0].kind == Panel::kLocation);
            }
            CHECK(left == 1);
            CHECK(right == 1);
        }
    }
}

TEST_CASE("What the signs of a known airport say", "[world][signs]") {
    world::Airfield airfield;
    airfield.length_m = 3000.0;
    airfield.stands = 4;
    airfield.heading_rad = 1.5707963267948966; // Runway 09-27.
    for (const int side : {1, -1}) {
        CAPTURE(side);
        airfield.apron_side = side;
        std::map<std::string, int> count;
        for (const AirportSign& sign : world::airport_signs(airfield, world::airport_layout(airfield))) {
            ++count[text_of(sign)];
        }
        // Someone who comes from the right of runway 09 looks north and has its beginning on the left.
        const std::string both = side > 0 ? "09R-27L" : "27R-09L";
        CHECK(count[side > 0 ? "=B !09R " : "=B !09L "] == 1);
        CHECK(count[side > 0 ? "!09R =B " : "!09L =B "] == 1);
        CHECK(count["=C !" + both + " "] == 1);
        CHECK(count["!" + both + " =D "] == 1);
        CHECK(count[side > 0 ? "=E !27L " : "=E !27R "] == 1);
        // In the middle both directions of the runway have a sign, at the ends only the one that arrives.
        CHECK((count["C> "] == 1 && count["<C "] == 1));
        CHECK(count[side > 0 ? "E> " : "<E "] == 1);
        CHECK(count[side > 0 ? "<E " : "E> "] == 0);
        CHECK((count["=A C> "] == 1 && count["<C =A "] == 1));
        CHECK(count.contains("=A D> "));
    }
}

TEST_CASE("Arrows point to the way they name", "[world][signs]") {
    for (const world::Airfield& airfield : terrain().airfields()) {
        const auto layout = world::airport_layout(airfield);
        std::vector<FieldPositionM> holds;
        for (const world::TaxiNode& node : layout.nodes) {
            if (node.kind == world::TaxiNode::Kind::kHold) {
                holds.push_back(node.position_m);
            }
        }
        std::ranges::sort(holds, {}, [](const FieldPositionM& hold) { return hold.y; });
        for (const AirportSign& sign : world::airport_signs(airfield, layout)) {
            for (const auto& panel : sign.panels) {
                if (panel.kind != Panel::kDirection) {
                    continue;
                }
                const FieldPositionM target = holds.at(static_cast<std::size_t>(panel.text.at(0) - 'B'));
                // The reader is on the runway or the taxiway, on the other side of the sign than the edge.
                const bool on_runway = std::abs(sign.position_m.x) < 60.0;
                const FieldPositionM reader(on_runway ? 0.0 : target.x * 2.0, sign.position_m.y);
                CHECK(glm::dot(target - reader, forward_of(sign)) > 10.0);
                const double to_right = glm::dot(target - reader, right_of(sign));
                CHECK((panel.arrow == Arrow::kRight ? to_right > 0.0 : to_right < 0.0));
            }
        }
    }
}

TEST_CASE("Markings lie on taxiway pavement and face up", "[world][signs]") {
    for (const world::Airfield& airfield : terrain().airfields()) {
        CAPTURE(airfield.ident);
        const auto layout = world::airport_layout(airfield);
        const core::MeshData mesh = world::taxi_markings(layout);
        REQUIRE(mesh.colors.size() == mesh.positions.size());
        int off = 0;
        for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
            // Lines end at the very edge, where float positions are good to a tenth of a millimetre.
            const FieldPositionM place(mesh.positions[i].x, -mesh.positions[i].z);
            const bool on_pavement = std::ranges::any_of(layout.pavements, [&](const Pavement& pavement) {
                return distance_m(place, pavement) < 0.001;
            });
            off += on_pavement ? 0 : 1;
            CHECK(mesh.normals[i].y > 0.999F);
        }
        CHECK(off == 0);
        for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
            const glm::vec3 a = mesh.positions[mesh.indices[i]];
            const glm::vec3 b = mesh.positions[mesh.indices[i + 1]];
            const glm::vec3 c = mesh.positions[mesh.indices[i + 2]];
            CHECK(glm::cross(b - a, c - a).y > 0.0F);
        }
    }
}

TEST_CASE("The solid lines of a holding position are on the side of the taxiway", "[world][signs]") {
    const world::Airfield& airfield = terrain().airfields().front();
    const auto layout = world::airport_layout(airfield);
    const core::MeshData mesh = world::taxi_markings(layout);
    const auto hold = std::ranges::find(layout.nodes, world::TaxiNode::Kind::kHold, &world::TaxiNode::kind);
    std::vector<double> painted_m(4, 0.0); // The length of paint in each line, from the runway outwards.
    for (std::size_t i = 0; i < mesh.positions.size(); i += 4) {
        const glm::dvec3 a(mesh.positions[i]);
        const glm::dvec3 c(mesh.positions[i + 2]);
        const glm::dvec3 middle = (a + c) / 2.0;
        const double out = std::abs(middle.x) - std::abs(hold->position_m.x);
        if (out > 0.0 && out < 2.1 && std::abs(a.x - c.x) < 0.31 &&
            std::abs(-middle.z - hold->position_m.y) < 11.6) {
            painted_m.at(static_cast<std::size_t>(out / 0.6)) += std::abs(a.z - c.z);
        }
    }
    CHECK_THAT(painted_m[0], WithinAbs(11.7, 0.6)); // Half of 23 m, and up to a dash more.
    CHECK_THAT(painted_m[1], WithinAbs(11.7, 0.6));
    CHECK_THAT(painted_m[2], WithinAbs(23.0, 0.01));
    CHECK_THAT(painted_m[3], WithinAbs(23.0, 0.01));
}

TEST_CASE("Boxes and letters face outwards", "[world][signs]") {
    core::MeshData mesh;
    world::add_box(mesh, {-1.0, 0.0, 1.0}, {2.0, 0.0, 0.0}, {0.0, 2.0, 0.0}, {0.0, 0.0, -2.0}, {});
    REQUIRE(mesh.indices.size() == 5 * 6);
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        const glm::vec3 from_middle = mesh.positions[i] - glm::vec3(0.0F, 1.0F, 0.0F);
        CHECK_THAT(glm::dot(from_middle, mesh.normals[i]), WithinAbs(1.0, 1e-6));
    }
    core::MeshData text;
    world::add_text(text, {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, "B2", 0.4, {});
    REQUIRE_FALSE(text.positions.empty());
    for (std::size_t i = 0; i < text.positions.size(); ++i) {
        CHECK(text.normals[i].z > 0.999F);
        CHECK(text.positions[i].x > -0.001F);
        CHECK(text.positions[i].x < 0.4F * core::text_width("B2"));
    }
}

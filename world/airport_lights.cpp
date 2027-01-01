#include "world/airport_lights.h"

#include "world/approach_guidance.h"
#include "world/field_frame.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace circuit::world {
namespace {

using Color = AirportLight::Color;
using Beam = AirportLight::Beam;

// docs/reference/AIRPORT_LIGHTS.md gives the source of each and says which were not checked.
constexpr double kEdgeSpacingM = 60.0;
constexpr double kOutsideEdgeM = 1.5;
constexpr double kThresholdSpacingM = 3.0;
constexpr double kCautionZoneM = 600.0;
constexpr double kCentrelineSpacingM = 30.0;
constexpr double kCentrelineCodedM = 900.0;
constexpr double kCentrelineRedM = 300.0;
constexpr double kApproachM = 900.0;
constexpr double kApproachSpacingM = 30.0;
constexpr double kSimpleApproachM = 420.0;
constexpr double kSimpleApproachSpacingM = 60.0;
constexpr double kCrossbarM = 300.0;
constexpr double kCrossbarWidthM = 30.0;
constexpr double kBarretteWidthM = 4.0;
constexpr double kTaxiwayOutsideM = 1.0;
constexpr double kLampHeightM = 0.35;

// About a tenth of full power, as towers set them on a clear night.
constexpr double kRunwayCd = 1'000.0;
constexpr double kThresholdCd = 1'000.0;
constexpr double kApproachCd = 2'000.0;
/// Runway edge lights shine a little to all sides, for pilots who circle the field.
constexpr double kCirclingCd = 50.0;
constexpr double kEndCd = 250.0;
constexpr double kCentrelineCd = 500.0;
constexpr double kTaxiwayCd = 5.0;
constexpr double kPapiCd = 15'000.0;

/// Number of equal steps no longer than `longest`.
int steps(double length, double longest) {
    return static_cast<int>(std::ceil(length / longest - 1e-9));
}

glm::dvec3 at(double right_m, double along_m, double height_m) {
    return {right_m, height_m, -along_m};
}

void add_runway(std::vector<AirportLight>& lights, const Airfield& airfield) {
    const double half_length = airfield.length_m / 2.0;
    const double edge = airfield.runway_width_m() / 2.0 + kOutsideEdgeM;
    const int lamps = steps(airfield.length_m, kEdgeSpacingM);
    for (int i = 0; i <= lamps; ++i) {
        for (const double side : {-1.0, 1.0}) {
            lights.push_back({Color::kWhite,
                              Beam::kAllRound,
                              at(side * edge, -half_length + airfield.length_m * i / lamps, kLampHeightM),
                              {0.0, 1.0, 0.0},
                              kCirclingCd});
        }
    }
    // Pilots moving along +1 and -1 see different colours in the same places, so every lamp is two lights,
    // each shining towards the pilots it is meant for.
    for (const double direction : {1.0, -1.0}) {
        const glm::dvec3 to_pilot(0.0, 0.0, direction);
        const auto left_m = [&](double along_m) { return half_length - direction * along_m; };

        const int edges = steps(airfield.length_m, kEdgeSpacingM);
        for (int i = 0; i <= edges; ++i) {
            const double along = -half_length + airfield.length_m * i / edges;
            const bool caution = left_m(along) < std::min(kCautionZoneM, airfield.length_m / 3.0);
            for (const double side : {-1.0, 1.0}) {
                lights.push_back({caution ? Color::kYellow : Color::kWhite, Beam::kOneWay,
                                  at(side * edge, along, kLampHeightM), to_pilot, kRunwayCd});
            }
        }
        // Green where this pilot's runway begins, red where it ends.
        const int across = steps(2.0 * edge, kThresholdSpacingM);
        for (int i = 0; i <= across; ++i) {
            const double right = -edge + 2.0 * edge * i / across;
            const double begin = -direction * (half_length + kOutsideEdgeM);
            lights.push_back({Color::kGreen, Beam::kOneWay, at(right, begin, 0.1), to_pilot, kThresholdCd});
            lights.push_back({Color::kRed, Beam::kOneWay, at(right, -begin, 0.1), to_pilot, kEndCd});
        }
        if (airfield.length_m > kCentrelineLightsFromM) {
            const int count = steps(airfield.length_m, kCentrelineSpacingM);
            for (int i = 1; i < count; ++i) {
                const double along = -half_length + airfield.length_m * i / count;
                const double left = left_m(along);
                const bool red = left <= kCentrelineRedM ||
                                 (left <= kCentrelineCodedM && (direction > 0.0 ? i : count - i) % 2 == 0);
                lights.push_back({red ? Color::kRed : Color::kWhite, Beam::kOneWay, at(0.0, along, 0.02),
                                  to_pilot, kCentrelineCd});
            }
        }
    }
}

/// White lights on the way to each threshold, with a bar across 300 m before it. Long runways have 900 m of
/// short bars, the others 420 m of single lamps.
void add_approach(std::vector<AirportLight>& lights, const Airfield& airfield) {
    const bool precision = airfield.length_m > kCentrelineLightsFromM;
    const double spacing = precision ? kApproachSpacingM : kSimpleApproachSpacingM;
    const auto count = std::lround((precision ? kApproachM : kSimpleApproachM) / spacing);
    for (const double direction : {1.0, -1.0}) {
        const auto add_bar = [&](double before_m, double width_m, int lamps) {
            for (int i = 0; i < lamps; ++i) {
                const double right =
                    lamps == 1 ? 0.0 : width_m * (static_cast<double>(i) / (lamps - 1) - 0.5);
                lights.push_back({Color::kWhite,
                                  Beam::kOneWay,
                                  at(right, -direction * (airfield.length_m / 2.0 + before_m), kLampHeightM),
                                  {0.0, 0.0, direction},
                                  kApproachCd});
            }
        };
        for (int i = 1; i <= count; ++i) {
            add_bar(i * spacing, kBarretteWidthM, precision ? 5 : 1);
        }
        add_bar(kCrossbarM + 1.0, kCrossbarWidthM, 11);
    }
}

void add_taxiway_edges(std::vector<AirportLight>& lights, const AirportLayout& layout) {
    const auto add = [&](const FieldPositionM& position) {
        // Where pavements join there is no edge. The margin keeps lamps off the shoulder of the runway too.
        const auto near = [&position](const Pavement& pavement) {
            const double margin = pavement.kind == Pavement::Kind::kRunway ? 5.0 : kTaxiwayOutsideM / 2.0;
            return position.x > pavement.from_m.x - margin && position.x < pavement.to_m.x + margin &&
                   position.y > pavement.from_m.y - margin && position.y < pavement.to_m.y + margin;
        };
        if (std::ranges::none_of(layout.pavements, near)) {
            lights.push_back({Color::kBlue,
                              Beam::kAllRound,
                              at(position.x, position.y, kLampHeightM),
                              {0.0, 1.0, 0.0},
                              kTaxiwayCd});
        }
    };
    for (const Pavement& pavement : layout.pavements) {
        if (pavement.kind == Pavement::Kind::kRunway) {
            continue;
        }
        const FieldPositionM from = pavement.from_m - kTaxiwayOutsideM;
        const FieldPositionM to = pavement.to_m + kTaxiwayOutsideM;
        const int across = steps(to.x - from.x, kEdgeSpacingM);
        for (int i = 0; i <= across; ++i) {
            const double x = glm::mix(from.x, to.x, static_cast<double>(i) / across);
            add({x, from.y});
            add({x, to.y});
        }
        const int along = steps(to.y - from.y, kEdgeSpacingM);
        for (int i = 1; i < along; ++i) { // The corners are done.
            const double y = glm::mix(from.y, to.y, static_cast<double>(i) / along);
            add({from.x, y});
            add({to.x, y});
        }
    }
}

void add_papi(std::vector<AirportLight>& lights, const Airfield& airfield) {
    const FieldFrame field(geodetic_from_map(airfield.centre_km, airfield.elevation_m), airfield.heading_rad);
    for (const bool opposite : {false, true}) {
        const double direction = opposite ? -1.0 : 1.0;
        const auto threshold = geodetic_from_map(
            map_from_field(airfield, {0.0, -direction * airfield.length_m / 2.0}), airfield.elevation_m);
        const double heading = airfield.heading_rad + (opposite ? glm::radians(180.0) : 0.0);
        const ApproachGuidance guidance(threshold, heading, airfield.runway_width_m());
        for (std::size_t i = 0; i < ApproachGuidance::kLights; ++i) {
            const glm::dvec3 place = guidance.lights_ecef_m()[i];
            const FieldFrame here(simulation::geodetic_from_ecef(place), heading);
            const double angle = ApproachGuidance::setting_rad(i);
            const glm::dvec3 axis = here.vector_to_ecef({0.0, std::cos(angle), -std::sin(angle)});
            lights.push_back({Color::kWhite, Beam::kApproachSlope,
                              field.position_to_local(place) + glm::dvec3(0.0, 0.5, 0.0),
                              glm::normalize(field.vector_to_local(axis)), kPapiCd});
        }
    }
}

glm::u8vec4 linear(Color color) {
    switch (color) {
    case Color::kWhite:
        return {255, 235, 205, 255};
    case Color::kYellow:
        return {255, 140, 5, 255};
    case Color::kRed:
        return {255, 8, 3, 255};
    case Color::kGreen:
        return {5, 255, 80, 255};
    case Color::kBlue:
        return {12, 40, 255, 255};
    }
    return {255, 255, 255, 255};
}

} // namespace

std::vector<AirportLight> airport_lights(const Airfield& airfield) {
    std::vector<AirportLight> lights;
    add_runway(lights, airfield);
    if (const double offset = parallel_runway_m(airfield); offset != 0) {
        const auto first = lights.size();
        add_runway(lights, airfield);
        for (auto i = first; i < lights.size(); ++i)
            lights[i].position_m.x += offset;
    }
    // Recessed green lights along A, with white floodlight heads above each service bay.
    const auto layout = airport_layout(airfield);
    const auto& taxi = layout.pavements.at(1);
    const double centre = (taxi.from_m.x + taxi.to_m.x) / 2;
    const int count = steps(airfield.length_m - 60, 30);
    for (int i = 0; i <= count; ++i) {
        const double y = (airfield.length_m - 60) * (static_cast<double>(i) / count - .5);
        lights.push_back({Color::kGreen, Beam::kAllRound, at(centre, y, .04), {0, 1, 0}, 12});
    }
    for (double end : {-1., 1.})
        lights.push_back({Color::kWhite,
                          Beam::kAllRound,
                          at(324. * airfield.apron_side, end * (layout.pavements.at(2).to_m.y - 7), 10.),
                          {0, 1, 0},
                          120});
    add_approach(lights, airfield);
    add_taxiway_edges(lights, layout);
    add_papi(lights, airfield);
    return lights;
}

void add_light(core::MeshData& mesh, const AirportLight& light, const glm::dvec3& position_m,
               const glm::dvec3& axis) {
    constexpr std::array<glm::dvec2, 4> kCorners{{{-1.0, -1.0}, {1.0, -1.0}, {-1.0, 1.0}, {1.0, 1.0}}};
    const glm::dvec3 across =
        glm::normalize(glm::cross(axis, std::abs(axis.x) < 0.7 ? glm::dvec3(1, 0, 0) : glm::dvec3(0, 1, 0)));
    const glm::dvec3 other = glm::cross(axis, across);
    const auto first = static_cast<std::uint32_t>(mesh.positions.size());
    for (const glm::dvec2& corner : kCorners) {
        // A centimetre of size, because triangles without any have no orientation.
        mesh.positions.emplace_back(position_m + 0.01 * (corner.x * across + corner.y * other));
        mesh.normals.emplace_back(axis);
        mesh.uvs.emplace_back(corner * glm::dvec2(light.intensity_cd, 1.0 + static_cast<double>(light.beam)));
        mesh.colors.push_back(linear(light.color));
    }
    for (const std::uint32_t index : {0U, 1U, 2U, 2U, 1U, 3U}) {
        mesh.indices.push_back(first + index);
    }
}

PlacedMesh light_mesh(const Airfield& airfield, const std::vector<AirportLight>& lights) {
    const FieldFrame field(geodetic_from_map(airfield.centre_km, airfield.elevation_m), airfield.heading_rad);
    PlacedMesh placed{field.position_to_ecef(glm::dvec3(0.0)), {}};
    for (const AirportLight& light : lights) {
        glm::dvec3 place = field.position_to_ecef(light.position_m);
        if (light.beam != Beam::kApproachSlope) {
            // The field follows the Earth: at the ends of a long runway it is 0.2 m below the tangent plane.
            auto ground = simulation::geodetic_from_ecef(place);
            ground.height_m = airfield.elevation_m + light.position_m.y;
            place = simulation::ecef_from_geodetic(ground);
        }
        add_light(placed.mesh, light, place - placed.centre_ecef_m, field.vector_to_ecef(light.axis));
    }
    return placed;
}

} // namespace circuit::world

#include "world/taxi_route.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <limits>
#include <queue>
#include <utility>

namespace circuit::world {
namespace {

constexpr double kInfinity = std::numeric_limits<double>::infinity();

std::size_t index(int node) {
    return static_cast<std::size_t>(node);
}

struct Distances {
    std::vector<double> to_goal_m;
    std::vector<int> next; ///< Towards the goal, or -1.
};

/// Dijkstra from the goal outwards, so that one search serves every start.
Distances distances_to(const AirportLayout& layout, int goal, bool runway_open) {
    Distances result{std::vector(layout.nodes.size(), kInfinity), std::vector(layout.nodes.size(), -1)};
    using Entry = std::pair<double, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    result.to_goal_m[index(goal)] = 0.0;
    open.emplace(0.0, goal);
    while (!open.empty()) {
        const auto [distance, here] = open.top();
        open.pop();
        if (distance > result.to_goal_m[index(here)]) {
            continue;
        }
        for (const TaxiEdge& edge : layout.edges) {
            if (edge.from != here && edge.to != here) {
                continue;
            }
            const int other = edge.from == here ? edge.to : edge.from;
            if (!runway_open && layout.nodes[index(other)].kind == TaxiNode::Kind::kRunway) {
                continue;
            }
            const double length =
                glm::distance(layout.nodes[index(here)].position_m, layout.nodes[index(other)].position_m);
            if (distance + length < result.to_goal_m[index(other)]) {
                result.to_goal_m[index(other)] = distance + length;
                result.next[index(other)] = here;
                open.emplace(distance + length, other);
            }
        }
    }
    return result;
}

FieldPositionM nearest_on(const FieldPositionM& a, const FieldPositionM& b, const FieldPositionM& position) {
    const glm::dvec2 line = b - a;
    const double squared = glm::dot(line, line);
    const double share = squared > 0.0 ? std::clamp(glm::dot(position - a, line) / squared, 0.0, 1.0) : 0.0;
    return a + line * share;
}

} // namespace

double TaxiRoute::length_m() const {
    double sum = 0.0;
    for (std::size_t i = 1; i < points.size(); ++i) {
        sum += glm::distance(points[i - 1], points[i]);
    }
    return sum;
}

TaxiRoute find_taxi_route(const AirportLayout& layout, const FieldPositionM& from, double heading_rad,
                          int goal_node) {
    const TaxiEdge* edge = nullptr;
    FieldPositionM start{0.0};
    double nearest_m = kInfinity;
    for (const TaxiEdge& candidate : layout.edges) {
        const FieldPositionM place = nearest_on(layout.nodes[index(candidate.from)].position_m,
                                                layout.nodes[index(candidate.to)].position_m, from);
        if (glm::distance(place, from) < nearest_m) {
            nearest_m = glm::distance(place, from);
            edge = &candidate;
            start = place;
        }
    }
    if (edge == nullptr) {
        return {};
    }
    const auto on_runway = [&](int node) {
        return layout.nodes[index(node)].kind == TaxiNode::Kind::kRunway;
    };
    const bool starts_on_runway = on_runway(edge->from) && on_runway(edge->to);
    const Distances distances = distances_to(layout, goal_node, starts_on_runway);

    const glm::dvec2 nose(std::sin(heading_rad), std::cos(heading_rad));
    double best = kInfinity;
    int first = -1;
    for (const int node : {edge->from, edge->to}) {
        const glm::dvec2 way = layout.nodes[index(node)].position_m - start;
        // Turning round on the runway costs more than any way around the airport.
        constexpr double kTurnRoundM = 1e5;
        const bool behind = starts_on_runway && glm::dot(way, nose) < 0.0;
        const double cost =
            glm::length(way) + distances.to_goal_m[index(node)] + (behind ? kTurnRoundM : 0.0);
        if (cost < best) {
            best = cost;
            first = node;
        }
    }
    TaxiRoute route;
    if (first < 0) {
        return route;
    }
    route.points.push_back(start);
    for (int node = first; node >= 0; node = distances.next[index(node)]) {
        const FieldPositionM& place = layout.nodes[index(node)].position_m;
        if (glm::distance(place, route.points.back()) > 0.01) {
            route.points.push_back(place);
        }
    }
    return route;
}

TaxiStep next_taxi_step(const TaxiRoute& route, const FieldPositionM& position) {
    const auto& points = route.points;
    std::size_t leg = 1; ///< The aircraft is between points[leg - 1] and points[leg].
    FieldPositionM place = points.front();
    double nearest_m = kInfinity;
    for (std::size_t i = 1; i < points.size(); ++i) {
        const FieldPositionM candidate = nearest_on(points[i - 1], points[i], position);
        // At a corner both legs are as near: the later one counts, or the turn would be announced again.
        if (glm::distance(candidate, position) <= nearest_m) {
            nearest_m = glm::distance(candidate, position);
            leg = i;
            place = candidate;
        }
    }
    TaxiStep step;
    for (; leg < points.size(); ++leg) {
        step.distance_m += glm::distance(place, points[leg]);
        if (leg + 1 == points.size()) {
            break;
        }
        const glm::dvec2 in = glm::normalize(points[leg] - points[leg - 1]);
        const glm::dvec2 out = glm::normalize(points[leg + 1] - points[leg]);
        if (glm::dot(in, out) < 0.866) { // More than 30 degrees.
            step.then = in.x * out.y - in.y * out.x > 0.0 ? TaxiStep::Then::kLeft : TaxiStep::Then::kRight;
            break;
        }
        place = points[leg];
    }
    return step;
}

} // namespace circuit::world

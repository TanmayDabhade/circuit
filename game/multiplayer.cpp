#include "game/multiplayer.h"

#include "engine/core/log.h"
#include "engine/net/invitation.h"
#include "game/chart.h"
#include "simulation/geodesy.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <format>
#include <glm/geometric.hpp>
#include <numbers>
#include <utility>

namespace circuit::game {
namespace {

using net::State;

constexpr std::uint32_t kStepsPerState = 3; // 20 a second.
constexpr double kUnseenS = 2.0;            ///< After this long without news an aircraft is not drawn.
constexpr std::size_t kNewsKept = 30;

std::string_view describe(net::Refusal refusal) {
    switch (refusal) {
    case net::Refusal::kInvitation:
        return "That game is over, or the invitation is an old one";
    case net::Refusal::kFull:
        return "The game is full";
    case net::Refusal::kVersion:
        return "The host has another version of Circuit";
    }
    return "";
}

} // namespace

net::State to_net(const simulation::AircraftState& state, double bay_opening, bool crashed,
                  std::uint32_t step) {
    State result;
    result.step = step;
    result.position_ecef_m = state.position_ecef_m;
    result.velocity_ecef_m_s = state.velocity_ecef_m_s;
    result.ecef_from_body = glm::quat(state.ecef_from_body);
    const auto set = [&result](State::Lever lever, double value) {
        result.levers.at(lever) = static_cast<float>(value);
    };
    set(State::kElevator, state.elevator);
    set(State::kAileron, state.aileron);
    set(State::kRudder, state.rudder);
    set(State::kNoseWheel, state.nose_wheel_rad);
    set(State::kTrailingFlap, state.trailing_edge_flap_rad);
    set(State::kLeadingFlap, state.leading_edge_flap_rad);
    set(State::kGear, state.gear_extension);
    set(State::kHook, state.hook);
    set(State::kSpeedBrake, state.speed_brake);
    set(State::kThrottle, state.throttle);
    set(State::kBays, bay_opening);
    result.on_ground = state.on_ground;
    result.crashed = crashed;
    return result;
}

simulation::AircraftState from_net(const net::State& state) {
    simulation::AircraftState result;
    result.position_ecef_m = state.position_ecef_m;
    result.velocity_ecef_m_s = glm::dvec3(state.velocity_ecef_m_s);
    result.ecef_from_body = glm::normalize(glm::dquat(state.ecef_from_body));
    const auto get = [&state](State::Lever lever) { return static_cast<double>(state.levers.at(lever)); };
    result.elevator = get(State::kElevator);
    result.aileron = get(State::kAileron);
    result.rudder = get(State::kRudder);
    result.nose_wheel_rad = get(State::kNoseWheel);
    result.trailing_edge_flap_rad = get(State::kTrailingFlap);
    result.leading_edge_flap_rad = get(State::kLeadingFlap);
    result.gear_extension = get(State::kGear);
    result.hook = get(State::kHook);
    result.speed_brake = get(State::kSpeedBrake);
    result.throttle = get(State::kThrottle);
    result.on_ground = state.on_ground;
    return result;
}

std::string words_for(const net::Event& event) {
    switch (event.kind) {
    case net::Event::Kind::kJoined:
        return std::format("{} joined the {} team", event.name,
                           event.team == net::Team::kBlue ? "blue" : "red");
    case net::Event::Kind::kLeft:
        return std::format("{} left", event.name);
    case net::Event::Kind::kToAll:
        return std::format("{}: {}", event.name, event.text);
    case net::Event::Kind::kToTeam:
        return std::format("{} (team): {}", event.name, event.text);
    case net::Event::Kind::kLanding:
        return std::format("{} landed at {}, {} points", event.name, event.text, event.score);
    }
    return {};
}

std::optional<std::size_t> airfield_for(net::Team team, std::string_view airport, const net::Roster& roster,
                                        std::uint16_t own_id, std::span<const world::Airfield> airfields) {
    const auto find = [&](std::string_view ident) -> std::optional<std::size_t> {
        const auto found = std::ranges::find(airfields, ident, &world::Airfield::ident);
        return found == airfields.end() ? std::nullopt
                                        : std::optional(static_cast<std::size_t>(found - airfields.begin()));
    };
    const auto now = find(airport);
    for (const net::RosterEntry& each : roster.players) {
        if (each.id != own_id && each.profile.team == team) {
            if (const auto with_friend = find(each.profile.airport)) {
                return with_friend == now ? std::nullopt : with_friend;
            }
        }
    }
    const Side opposing = team == net::Team::kBlue ? Side::kRed : Side::kBlue;
    if (!now || side_of(airfields[*now]) != opposing) {
        return std::nullopt;
    }
    std::optional<std::size_t> best;
    const auto away_km = [&](std::size_t i) {
        return glm::distance(airfields[i].centre_km, airfields[*now].centre_km);
    };
    for (std::size_t i = 0; i < airfields.size(); ++i) {
        if (side_of(airfields[i]) != opposing && (!best || away_km(i) < away_km(*best))) {
            best = i;
        }
    }
    return best;
}

std::optional<std::string> traffic_warning(const simulation::AircraftState& own,
                                           std::span<const OtherPilot> pilots) {
    // As in the old simulator, except for the last: two that fly together do not want to hear about it.
    constexpr double kAheadS = 25.0;
    constexpr double kBesideM = 300.0;
    constexpr double kAboveM = 150.0;
    constexpr double kTogetherM_s = 30.0;
    if (own.on_ground) {
        return std::nullopt;
    }
    const simulation::LocalFrame here(simulation::geodetic_from_ecef(own.position_ecef_m));
    std::optional<std::string> result;
    double soonest_s = kAheadS;
    for (const OtherPilot& other : pilots) {
        const glm::dvec3 away = here.position_to_local(other.state.position_ecef_m);
        const glm::dvec3 drift = here.vector_to_local(other.state.velocity_ecef_m_s - own.velocity_ecef_m_s);
        const double speed = glm::length(drift);
        if (other.state.on_ground || other.crashed || speed < kTogetherM_s) {
            continue;
        }
        const double closest_s = -glm::dot(away, drift) / (speed * speed);
        const glm::dvec3 then = away + drift * closest_s;
        if (closest_s <= 0.0 || closest_s >= soonest_s || std::hypot(then.x, then.z) > kBesideM ||
            std::abs(then.y) > kAboveM) {
            continue;
        }
        soonest_s = closest_s;
        const glm::dvec3 nose = here.vector_to_local(own.ecef_from_body * glm::dvec3(0.0, 0.0, -1.0));
        const double bearing = std::atan2(away.x, -away.z) - std::atan2(nose.x, -nose.z);
        const auto hour = (std::lround(bearing / (std::numbers::pi / 6.0)) % 12 + 12) % 12;
        result = std::format("Traffic, {}, {} o'clock", other.name, hour == 0 ? 12 : hour);
    }
    return result;
}

double Multiplayer::now_s() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void Multiplayer::start(std::vector<net::Address> relays, std::uint32_t token, const net::Profile& profile,
                        const net::Conditions& conditions) {
    auto socket = net::UdpSocket::open(0);
    if (!socket) {
        problem_ = socket.error().message;
        core::log_warning("{}", problem_);
        relay_.reset();
        code_.clear();
        return;
    }
    socket_.emplace(std::move(socket).value());
    client_ = std::make_unique<net::Client>(std::move(relays), token, profile, conditions, now_s());
}

void Multiplayer::host(const net::Profile& profile, const net::Conditions& conditions,
                       FromOutside from_outside) {
    leave();
    auto relay = net::RelayHost::start(profile.name);
    if (!relay) {
        problem_ = relay.error().message;
        core::log_warning("{}", problem_);
        return;
    }
    relay_ = std::move(relay).value();
    net::Invitation invitation = relay_->invitation();
    if (from_outside.address) {
        invitation.public_ip = from_outside.address->ip;
        invitation.public_port = from_outside.address->port;
    } else if (from_outside.routers && invitation.home_ip != 0) {
        mapping_ = std::make_unique<net::PortMapping>(invitation.port, invitation.home_ip,
                                                      *std::move(from_outside.routers));
    }
    core::log_info("Hosting a game on port {}", invitation.port);
    code_ = invitation.addresses().empty() ? std::string() : net::code_of(invitation);
    start({{net::kLoopbackIp, invitation.port}}, invitation.token, profile, conditions);
}

void Multiplayer::join(std::string_view code, const net::Profile& profile,
                       const net::Conditions& conditions) {
    leave();
    const auto invitation = net::invitation_from_code(code);
    if (!invitation) {
        problem_ = code.empty() ? "Paste or type an invitation first"
                                : "That is not a whole invitation. Copy it again";
        return;
    }
    start(invitation->addresses(), invitation->token, profile, conditions);
    code_ = net::code_of(*invitation);
}

void Multiplayer::join_nearby(std::size_t index, const net::Profile& profile,
                              const net::Conditions& conditions) {
    const auto games = nearby();
    if (index >= games.size()) {
        return;
    }
    leave();
    const net::NearbyGames::Game& game = games[index];
    start({game.address}, game.beacon.token, profile, conditions);
    code_ = net::code_of({.token = game.beacon.token, .port = game.address.port, .home_ip = game.address.ip});
}

void Multiplayer::leave() {
    if (client_) {
        std::vector<net::Datagram> out;
        client_->leave(out);
        send(out);
    }
    client_.reset();
    mapping_.reset();
    relay_.reset(); // Tells the others, if it was ours.
    socket_.reset();
    code_.clear();
    problem_.clear();
    news_.clear();
}

void Multiplayer::look_around() {
    if (listened_) {
        return;
    }
    listened_ = true;
    if (auto listener = net::UdpSocket::open_shared(net::kBeaconPort)) {
        listener_.emplace(std::move(listener).value());
    } else {
        core::log_info("Games in this network are not listed. {}", listener.error().message);
    }
}

std::vector<net::NearbyGames::Game> Multiplayer::nearby() {
    return nearby_.games(now_s());
}

void Multiplayer::send(const std::vector<net::Datagram>& out) const {
    if (socket_) {
        for (const net::Datagram& each : out) {
            socket_->send(each.to, each.bytes);
        }
    }
}

void Multiplayer::update() {
    if (relay_ && mapping_) {
        if (const auto address = mapping_->address()) {
            net::Invitation invitation = relay_->invitation();
            invitation.public_ip = address->ip;
            invitation.public_port = address->port;
            code_ = net::code_of(invitation);
        }
    }
    std::array<std::uint8_t, 2048> buffer{};
    constexpr int kMostAtOnce = 2000;
    const double now = now_s();
    for (int i = 0; listener_ && i < kMostAtOnce; ++i) {
        const auto received = listener_->receive(buffer);
        if (!received) {
            break;
        }
        nearby_.hear(received->from, std::span(buffer).first(received->size), now);
    }
    if (!active() || !socket_) {
        return;
    }
    for (int i = 0; i < kMostAtOnce; ++i) {
        const auto received = socket_->receive(buffer);
        if (!received) {
            break;
        }
        client_->receive(received->from, std::span(buffer).first(received->size), now);
    }
    std::vector<net::Datagram> out;
    client_->tick(now, out);
    send(out);
    for (const net::Event& event : client_->take_events()) {
        news_.push_back({words_for(event), event.kind, event.team, now});
    }
    if (news_.size() > kNewsKept) {
        news_.erase(news_.begin(), news_.end() - static_cast<std::ptrdiff_t>(kNewsKept));
    }
    if (client_->given_up()) {
        core::log_info("Multiplayer: {}", status());
        relay_.reset();
        code_.clear();
    }
}

void Multiplayer::fly(const simulation::AircraftState& state, double bay_opening, bool crashed, int steps) {
    step_ += static_cast<std::uint32_t>(steps);
    if (!active() || step_ - sent_step_ < kStepsPerState) {
        return;
    }
    sent_step_ = step_;
    std::vector<net::Datagram> out;
    client_->send(to_net(state, bay_opening, crashed, step_), out);
    send(out);
}

void Multiplayer::say(net::Say::Kind kind, std::string_view text, int score) {
    if (!joined()) {
        return;
    }
    client_->say(kind, text, score);
    // The others hear it from the relay, and this player at once. The relay may have changed the name.
    const net::RosterEntry* const self = client_->player(client_->id());
    net::Event own{.kind = kind == net::Say::Kind::kToAll    ? net::Event::Kind::kToAll
                           : kind == net::Say::Kind::kToTeam ? net::Event::Kind::kToTeam
                                                             : net::Event::Kind::kLanding,
                   .player = client_->id(),
                   .team = client_->profile().team,
                   .score = static_cast<std::uint16_t>(std::clamp(score, 0, net::kMaxScore)),
                   .name = self != nullptr ? self->profile.name : client_->profile().name,
                   .text = net::cleaned(text, net::kMaxTextBytes)};
    news_.push_back({words_for(own), own.kind, own.team, now_s()});
}

void Multiplayer::talk(std::span<const net::Voice> voices) {
    if (!active()) {
        return;
    }
    std::vector<net::Datagram> out;
    for (const net::Voice& each : voices) {
        client_->send(each, out);
    }
    send(out);
}

std::vector<net::Voice> Multiplayer::take_voices() {
    return active() ? client_->take_voices() : std::vector<net::Voice>();
}

std::vector<OtherPilot> Multiplayer::pilots() const {
    std::vector<OtherPilot> result;
    if (!active()) {
        return result;
    }
    const double now = now_s();
    for (const auto& [id, track] : client_->tracks()) {
        const net::RosterEntry* const entry = client_->player(id);
        const auto state = track.sample(now);
        if (entry == nullptr || !state || track.silence_s(now) > kUnseenS) {
            continue;
        }
        result.push_back({id, entry->profile.name, entry->profile.team, entry->profile.aircraft,
                          from_net(*state), static_cast<double>(state->levers[State::kBays]),
                          state->crashed});
    }
    return result;
}

std::optional<net::PortMapping::State> Multiplayer::router() const {
    return mapping_ ? std::optional(mapping_->state()) : std::nullopt;
}

std::string Multiplayer::status() const {
    if (!client_) {
        return problem_;
    }
    const std::size_t count = client_->roster().players.size();
    switch (client_->status()) {
    case net::Client::Status::kJoining:
        return relay_ ? "Opening the game" : "Joining";
    case net::Client::Status::kJoined:
        return std::format("{}, {} {}", relay_ ? "You are the host" : "You are in the game", count,
                           count == 1 ? "pilot" : "pilots");
    case net::Client::Status::kReconnecting:
        return "The connection is lost, trying again";
    case net::Client::Status::kUnreachable:
        return "No answer from the host. Is the game still open, and does a firewall let Circuit through?";
    case net::Client::Status::kRefused:
        return std::string(describe(client_->refusal()));
    case net::Client::Status::kOver:
        return "The host has ended the game";
    }
    return {};
}

std::optional<double> Multiplayer::game_time_s() const {
    return active() ? client_->game_time_s(now_s()) : std::nullopt;
}

} // namespace circuit::game

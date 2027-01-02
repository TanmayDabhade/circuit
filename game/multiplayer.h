#pragma once

#include "engine/core/result.h"
#include "engine/net/client.h"
#include "engine/net/nearby_games.h"
#include "engine/net/port_mapping.h"
#include "engine/net/relay_host.h"
#include "engine/net/udp_socket.h"
#include "simulation/aircraft_state.h"
#include "world/terrain_function.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::game {

/// Another player's aircraft, as it is drawn now.
struct OtherPilot {
    std::uint16_t id = 0;
    std::string name;
    net::Team team = net::Team::kBlue;
    std::string aircraft; ///< A folder in assets/aircraft.
    simulation::AircraftState state;
    double bay_opening = 0.0;
    bool crashed = false;
};

/// What the others need to draw an aircraft, and back. Only what is drawn comes back.
net::State to_net(const simulation::AircraftState& state, double bay_opening, bool crashed,
                  std::uint32_t step);
simulation::AircraftState from_net(const net::State& state);

/// "GOOSE: on final", "GOOSE landed at BHAL, 912 points"
std::string words_for(const net::Event& event);

/// Where to fly from after joining: with the first friend of the own team, or else, if `airport` belongs to
/// the other side, from the nearest field that does not. Nothing to stay.
std::optional<std::size_t> airfield_for(net::Team team, std::string_view airport, const net::Roster& roster,
                                        std::uint16_t own_id, std::span<const world::Airfield> airfields);

/// "Traffic, GOOSE, 2 o'clock" for the first aircraft that will pass within 300 m, and 150 m of height, in
/// the next 25 s. Not for one that flies along, and not on the ground. Nothing if all is clear.
std::optional<std::string> traffic_warning(const simulation::AircraftState& own,
                                           std::span<const OtherPilot> pilots);

/// The player's part in a game with others, through launch screens and flights. Nothing is sent or listened
/// to before the player asks for it.
class Multiplayer {
public:
    struct News {
        std::string text;
        net::Event::Kind kind = net::Event::Kind::kToAll;
        net::Team team = net::Team::kBlue;
        double time_s = 0.0; ///< On the clock of now_s().
    };

    Multiplayer() = default;
    Multiplayer(const Multiplayer&) = delete;
    Multiplayer& operator=(const Multiplayer&) = delete;
    ~Multiplayer() { leave(); }

    /// How friends outside this network get to a game that is hosted here.
    struct FromOutside {
        std::optional<net::PortMapping::Routers> routers; ///< Whom to ask for a port; nobody if empty.
        std::optional<net::Address> address;              ///< Known already, with a port forwarded by hand.
    };
    /// Opens a game and joins it.
    void host(const net::Profile& profile, const net::Conditions& conditions, FromOutside from_outside);
    /// What the router does for a game hosted here. Nothing if it was not asked.
    std::optional<net::PortMapping::State> router() const;
    /// With an invitation as it was pasted.
    void join(std::string_view code, const net::Profile& profile, const net::Conditions& conditions);
    /// One of nearby().
    void join_nearby(std::size_t index, const net::Profile& profile, const net::Conditions& conditions);
    void leave();

    /// Listens for games in the local network from now on.
    void look_around();
    std::vector<net::NearbyGames::Game> nearby();

    /// Once per frame, and now and then while something loads.
    void update();
    /// After the simulation advanced by `steps`. Sends at most 20 times a second.
    void fly(const simulation::AircraftState& state, double bay_opening, bool crashed, int steps);
    void say(net::Say::Kind kind, std::string_view text, int score = 0);

    /// The radio's channel: net::kSquadChannel, a private one from 1, or net::kRadioOff. It stays from game
    /// to game.
    void tune(std::uint8_t channel) { channel_ = channel; }
    std::uint8_t channel() const { return channel_; }
    void talk(std::span<const net::Voice> voices);
    /// What others said on this channel since the last call.
    std::vector<net::Voice> take_voices();

    /// In a game, or on the way into one.
    bool active() const { return client_ != nullptr && !client_->given_up(); }
    bool joined() const { return active() && client_->status() != net::Client::Status::kJoining; }
    bool hosting() const { return relay_ != nullptr; }
    /// Null unless active().
    net::Client* client() { return active() ? client_.get() : nullptr; }
    const net::Client* client() const { return active() ? client_.get() : nullptr; }
    /// Everybody but this player whose aircraft can be seen.
    std::vector<OtherPilot> pilots() const;
    /// To copy and send to friends. Empty if there is none.
    const std::string& code() const { return code_; }
    /// How it is going, or what went wrong.
    std::string status() const;
    bool trouble() const { return !active() && !status().empty(); }
    /// The last messages and arrivals, newest last.
    const std::vector<News>& news() const { return news_; }
    /// How long the game has gone on, the same for everybody.
    std::optional<double> game_time_s() const;
    static double now_s();

private:
    void start(std::vector<net::Address> relays, std::uint32_t token, const net::Profile& profile,
               const net::Conditions& conditions);
    void send(const std::vector<net::Datagram>& out) const;

    std::optional<net::UdpSocket> socket_;
    std::unique_ptr<net::RelayHost> relay_;
    std::unique_ptr<net::PortMapping> mapping_;
    std::unique_ptr<net::Client> client_; ///< Null outside a game.
    std::string code_;
    std::string problem_; ///< Instead of a client.
    std::optional<net::UdpSocket> listener_;
    bool listened_ = false;
    net::NearbyGames nearby_;
    std::vector<News> news_;
    std::uint8_t channel_ = net::kSquadChannel;
    std::uint32_t step_ = 0;
    std::uint32_t sent_step_ = 0;
};

} // namespace circuit::game

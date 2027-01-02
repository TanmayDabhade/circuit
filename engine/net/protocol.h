#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

/// What games say to each other. Every datagram is one message. docs/reference/MULTIPLAYER.md has the layout.
namespace circuit::net {

inline constexpr std::uint8_t kProtocolVersion = 4; ///< 1 was the old simulator's.
inline constexpr std::size_t kMaxDatagramBytes = 1200;
inline constexpr std::size_t kMaxPlayers = 16;
inline constexpr std::size_t kMaxNameBytes = 24;
inline constexpr std::size_t kMaxIdBytes = 8;
inline constexpr std::size_t kMaxTextBytes = 120;
inline constexpr int kMaxScore = 1000;
inline constexpr double kStateStepsPerSecond = 60.0;

/// What a player's radio is tuned to: the own team, one of the private channels, which both teams can use, or
/// nothing.
inline constexpr std::uint8_t kSquadChannel = 0;
inline constexpr std::uint8_t kPrivateChannels = 4; ///< Numbered from 1.
inline constexpr std::uint8_t kRadioOff = kPrivateChannels + 1;
/// 40 ms at 8,000 samples a second with 4 bits for each.
inline constexpr std::size_t kVoiceBytes = 160;
inline constexpr double kVoiceFrameS = 0.04;

enum class Team : std::uint8_t { kBlue, kRed };

/// What a player chose.
struct Profile {
    std::string name;
    Team team = Team::kBlue;
    std::string aircraft; ///< A folder in assets/aircraft.
    std::string airport;  ///< Its identifier.
    std::uint8_t channel = kSquadChannel;

    bool operator==(const Profile&) const = default;
};

/// The same for everybody in a game.
struct Conditions {
    std::uint16_t local_time_min = 0; ///< Since midnight.
    std::uint8_t clouds = 0;          ///< A number that only the game understands.

    bool operator==(const Conditions&) const = default;
};

/// Asks to join, and once a second says that the player is still there and what they chose.
struct Hello {
    std::uint32_t token = 0; ///< From the invitation.
    Profile profile;
    Conditions conditions; ///< They count if nobody has been in the game for longer.

    bool operator==(const Hello&) const = default;
};

struct Welcome {
    std::uint16_t id = 0;
    std::uint8_t slot = 0; ///< A starting place that no other player has, from 0.

    bool operator==(const Welcome&) const = default;
};

enum class Refusal : std::uint8_t { kInvitation, kFull, kVersion };
/// Keeps its layout in all versions, so that old and new games can tell each other that they differ.
struct Reject {
    Refusal reason = Refusal::kInvitation;

    bool operator==(const Reject&) const = default;
};

/// One aircraft after one simulation step.
struct State {
    enum Lever : std::uint8_t {
        kElevator,     ///< -1 to 1, as are aileron and rudder.
        kAileron,      //
        kRudder,       //
        kNoseWheel,    ///< Radians, -1 to 1.
        kTrailingFlap, ///< Radians, 0 to 1.5, as is the leading edge.
        kLeadingFlap,  //
        kGear,         ///< 0 to 1, as is the rest.
        kHook,         //
        kSpeedBrake,   //
        kThrottle,     //
        kBays,         //
        kLeverCount
    };
    std::uint16_t player = 0; ///< The relay fills it in.
    std::uint32_t step = 0;   ///< Counts on through all flights of a game.
    glm::dvec3 position_ecef_m{0.0};
    glm::vec3 velocity_ecef_m_s{0.0F};
    glm::quat ecef_from_body{1.0F, 0.0F, 0.0F, 0.0F};
    std::array<float, kLeverCount> levers{};
    bool on_ground = false;
    bool crashed = false;

    bool operator==(const State&) const = default;
};

struct RosterEntry {
    std::uint16_t id = 0;
    Profile profile;
    std::uint16_t best_score = 0; ///< Of this player's landings in this game. 0 is none.

    bool operator==(const RosterEntry&) const = default;
};
struct Roster {
    std::uint32_t clock_ms = 0; ///< Since the game began.
    Conditions conditions;
    std::vector<RosterEntry> players; ///< The one who has been there longest first.

    bool operator==(const Roster&) const = default;
};

/// A player's message, sent again until the relay confirms it.
struct Say {
    enum class Kind : std::uint8_t { kToAll, kToTeam, kLanding };
    std::uint16_t serial = 0;
    Kind kind = Kind::kToAll;
    std::uint16_t score = 0; ///< Of a landing.
    std::string text;        ///< Where, for a landing.

    bool operator==(const Say&) const = default;
};
struct Heard {
    std::uint16_t serial = 0;

    bool operator==(const Heard&) const = default;
};

/// News from the relay, sent again until the player confirms it. Each player's are numbered from 1.
struct Event {
    enum class Kind : std::uint8_t { kJoined, kLeft, kToAll, kToTeam, kLanding };
    std::uint32_t number = 0;
    Kind kind = Kind::kJoined;
    std::uint16_t player = 0;
    Team team = Team::kBlue;
    std::uint16_t score = 0;
    std::string name = {}; ///< The player may be gone when this arrives.
    std::string text = {};

    bool operator==(const Event&) const = default;
};
struct Acknowledge {
    std::uint32_t number = 0; ///< This event and all before it have arrived.

    bool operator==(const Acknowledge&) const = default;
};

/// Somebody leaves; from the relay, the game is over.
struct Bye {
    bool operator==(const Bye&) const = default;
};

/// Shouted into the local network once a second by whoever hosts a game.
struct Beacon {
    std::uint32_t token = 0;
    std::uint16_t port = 0;
    std::uint8_t players = 0;
    std::string name; ///< Of the host.

    bool operator==(const Beacon&) const = default;
};

/// A moment of speech, in IMA ADPCM. It can be heard without the ones before it, for some get lost.
struct Voice {
    std::uint16_t player = 0; ///< The relay fills it in.
    std::uint8_t channel = kSquadChannel;
    std::uint16_t burst = 0;    ///< Another number each time the key is pressed.
    std::uint16_t sequence = 0; ///< Within the burst, from 0.
    bool last = false;          ///< The key was released.
    std::int16_t predictor = 0; ///< The decoder's state before the first sample, as is the next.
    std::uint8_t step_index = 0;
    std::array<std::uint8_t, kVoiceBytes> samples{};

    bool operator==(const Voice&) const = default;
};

using Message =
    std::variant<Hello, Welcome, Reject, State, Roster, Say, Heard, Event, Acknowledge, Bye, Beacon, Voice>;
using Bytes = std::vector<std::uint8_t>;

Bytes encode(const Message& message);
/// Nothing for anything that is not a whole, sensible message of this version.
std::optional<Message> decode(std::span<const std::uint8_t> bytes);
/// Whether it comes from a game of another version.
bool is_other_version(std::span<const std::uint8_t> bytes);

/// At most `most` printable ASCII characters, without blanks at either end.
std::string cleaned(std::string_view text, std::size_t most);

} // namespace circuit::net

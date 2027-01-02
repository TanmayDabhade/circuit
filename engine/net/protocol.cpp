#include "engine/net/protocol.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <glm/geometric.hpp>
#include <utility>

namespace circuit::net {
namespace {

constexpr std::array<std::uint8_t, 2> kMagic{'C', 'I'};
constexpr std::size_t kVersionAt = 2;
constexpr std::size_t kTypeAt = 3;
constexpr std::size_t kHeaderBytes = 4;
/// Of Reject, which is its variant index in this version and stays this number.
constexpr std::uint8_t kRejectType = 2;
static_assert(std::is_same_v<std::variant_alternative_t<kRejectType, Message>, Reject>);

// Nothing in the game is deeper than the sea or near space, or faster than this.
constexpr double kLeastRadiusM = 6'300'000.0;
constexpr double kMostRadiusM = 6'600'000.0;
constexpr float kMostSpeedM_s = 2'000.0F;

constexpr std::uint8_t kMostVoiceStep = 88; ///< Of 89 in IMA ADPCM.

/// Even, so that a stick in the middle is exactly there.
constexpr float kLeverSteps = 254.0F;

struct Range {
    float from;
    float to;
};
constexpr Range range_of(std::size_t lever) {
    if (lever <= State::kNoseWheel) {
        return {-1.0F, 1.0F};
    }
    return lever <= State::kLeadingFlap ? Range{0.0F, 1.5F} : Range{0.0F, 1.0F};
}

class Writer {
public:
    explicit Writer(std::size_t type) {
        bytes_.assign(kMagic.begin(), kMagic.end());
        bytes_.push_back(kProtocolVersion);
        bytes_.push_back(static_cast<std::uint8_t>(type));
    }
    /// Least significant byte first.
    template <typename Unsigned> void put(Unsigned value) {
        for (std::size_t i = 0; i < sizeof(Unsigned); ++i) {
            bytes_.push_back(static_cast<std::uint8_t>(static_cast<std::uint64_t>(value) >> (8 * i)));
        }
    }
    void put(float value) { put(std::bit_cast<std::uint32_t>(value)); }
    void put(double value) { put(std::bit_cast<std::uint64_t>(value)); }
    void put(std::string_view text, std::size_t most) {
        const std::string clean = cleaned(text, most);
        put(static_cast<std::uint8_t>(clean.size()));
        bytes_.insert(bytes_.end(), clean.begin(), clean.end());
    }
    void put(const Profile& profile) {
        put(profile.name, kMaxNameBytes);
        put(static_cast<std::uint8_t>(profile.team));
        put(profile.aircraft, kMaxIdBytes);
        put(profile.airport, kMaxIdBytes);
        put(profile.channel);
    }
    void put(const Conditions& conditions) {
        put(conditions.local_time_min);
        put(conditions.clouds);
    }
    Bytes take() { return std::move(bytes_); }

private:
    Bytes bytes_;
};

/// After a mistake everything reads as zero, and whole() is false.
class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes) : left_(bytes) {}

    template <typename Unsigned> Unsigned get() {
        if (left_.size() < sizeof(Unsigned)) {
            fail();
            return {};
        }
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < sizeof(Unsigned); ++i) {
            value |= static_cast<std::uint64_t>(left_[i]) << (8 * i);
        }
        left_ = left_.subspan(sizeof(Unsigned));
        return static_cast<Unsigned>(value);
    }
    float get_float() { return std::bit_cast<float>(get<std::uint32_t>()); }
    double get_double() { return std::bit_cast<double>(get<std::uint64_t>()); }
    template <typename Enum> Enum get_enum(Enum last) {
        const auto value = get<std::uint8_t>();
        if (value > static_cast<std::uint8_t>(last)) {
            fail();
            return {};
        }
        return static_cast<Enum>(value);
    }
    std::string get_text(std::size_t most) {
        const std::size_t size = get<std::uint8_t>();
        if (size > most || size > left_.size()) {
            fail();
            return {};
        }
        std::string text(left_.begin(), left_.begin() + static_cast<std::ptrdiff_t>(size));
        left_ = left_.subspan(size);
        return cleaned(text, most);
    }
    Profile get_profile() {
        Profile profile;
        profile.name = get_text(kMaxNameBytes);
        profile.team = get_enum(Team::kRed);
        profile.aircraft = get_text(kMaxIdBytes);
        profile.airport = get_text(kMaxIdBytes);
        profile.channel = get<std::uint8_t>();
        if (profile.channel > kRadioOff) {
            fail();
        }
        return profile;
    }
    Conditions get_conditions() {
        Conditions conditions;
        conditions.local_time_min = get<std::uint16_t>();
        conditions.clouds = get<std::uint8_t>();
        if (conditions.local_time_min >= 24 * 60) {
            fail();
        }
        return conditions;
    }
    void fail() {
        good_ = false;
        left_ = {};
    }
    bool whole() const { return good_ && left_.empty(); }

private:
    std::span<const std::uint8_t> left_;
    bool good_ = true;
};

void write(Writer& out, const Hello& hello) {
    out.put(hello.token);
    out.put(hello.profile);
    out.put(hello.conditions);
}
void write(Writer& out, const Welcome& welcome) {
    out.put(welcome.id);
    out.put(welcome.slot);
}
void write(Writer& out, const Reject& reject) {
    out.put(static_cast<std::uint8_t>(reject.reason));
}
void write(Writer& out, const State& state) {
    out.put(state.player);
    out.put(state.step);
    for (int i = 0; i < 3; ++i) {
        out.put(state.position_ecef_m[i]);
    }
    for (int i = 0; i < 3; ++i) {
        out.put(state.velocity_ecef_m_s[i]);
    }
    for (const float part :
         {state.ecef_from_body.w, state.ecef_from_body.x, state.ecef_from_body.y, state.ecef_from_body.z}) {
        out.put(part);
    }
    for (std::size_t i = 0; i < state.levers.size(); ++i) {
        const auto [from, to] = range_of(i);
        const float share = std::clamp((state.levers.at(i) - from) / (to - from), 0.0F, 1.0F);
        out.put(static_cast<std::uint8_t>(std::lround(share * kLeverSteps)));
    }
    out.put(static_cast<std::uint8_t>((state.on_ground ? 1 : 0) | (state.crashed ? 2 : 0)));
}
void write(Writer& out, const Roster& roster) {
    out.put(roster.clock_ms);
    out.put(roster.conditions);
    const std::size_t count = std::min(roster.players.size(), kMaxPlayers);
    out.put(static_cast<std::uint8_t>(count));
    for (std::size_t i = 0; i < count; ++i) {
        out.put(roster.players[i].id);
        out.put(roster.players[i].profile);
        out.put(roster.players[i].best_score);
    }
}
void write(Writer& out, const Say& say) {
    out.put(say.serial);
    out.put(static_cast<std::uint8_t>(say.kind));
    out.put(say.score);
    out.put(say.text, kMaxTextBytes);
}
void write(Writer& out, const Heard& heard) {
    out.put(heard.serial);
}
void write(Writer& out, const Event& event) {
    out.put(event.number);
    out.put(static_cast<std::uint8_t>(event.kind));
    out.put(event.player);
    out.put(static_cast<std::uint8_t>(event.team));
    out.put(event.score);
    out.put(event.name, kMaxNameBytes);
    out.put(event.text, kMaxTextBytes);
}
void write(Writer& out, const Acknowledge& acknowledge) {
    out.put(acknowledge.number);
}
void write(Writer& /*out*/, const Bye& /*bye*/) {}
void write(Writer& out, const Beacon& beacon) {
    out.put(beacon.token);
    out.put(beacon.port);
    out.put(beacon.players);
    out.put(beacon.name, kMaxNameBytes);
}
void write(Writer& out, const Voice& voice) {
    out.put(voice.player);
    out.put(voice.channel);
    out.put(voice.burst);
    out.put(voice.sequence);
    out.put(static_cast<std::uint8_t>(voice.last ? 1 : 0));
    out.put(static_cast<std::uint16_t>(voice.predictor));
    out.put(voice.step_index);
    for (const std::uint8_t each : voice.samples) {
        out.put(each);
    }
}

void read(Reader& in, Hello& hello) {
    hello.token = in.get<std::uint32_t>();
    hello.profile = in.get_profile();
    hello.conditions = in.get_conditions();
}
void read(Reader& in, Welcome& welcome) {
    welcome.id = in.get<std::uint16_t>();
    welcome.slot = in.get<std::uint8_t>();
}
void read(Reader& in, Reject& reject) {
    reject.reason = in.get_enum(Refusal::kVersion);
}
void read(Reader& in, State& state) {
    state.player = in.get<std::uint16_t>();
    state.step = in.get<std::uint32_t>();
    for (int i = 0; i < 3; ++i) {
        state.position_ecef_m[i] = in.get_double();
    }
    for (int i = 0; i < 3; ++i) {
        state.velocity_ecef_m_s[i] = in.get_float();
    }
    glm::quat& turn = state.ecef_from_body;
    for (float* const part : {&turn.w, &turn.x, &turn.y, &turn.z}) {
        *part = in.get_float();
    }
    for (std::size_t i = 0; i < state.levers.size(); ++i) {
        const auto [from, to] = range_of(i);
        state.levers.at(i) =
            from + (to - from) * std::min(static_cast<float>(in.get<std::uint8_t>()) / kLeverSteps, 1.0F);
    }
    const auto flags = in.get<std::uint8_t>();
    state.on_ground = (flags & 1U) != 0;
    state.crashed = (flags & 2U) != 0;
    // Written so that a NaN fails too.
    const double radius_m = glm::length(state.position_ecef_m);
    const float size = glm::dot(turn, turn);
    if (!(radius_m > kLeastRadiusM && radius_m < kMostRadiusM) ||
        !(glm::length(state.velocity_ecef_m_s) < kMostSpeedM_s) || !(size > 0.9F && size < 1.1F)) {
        in.fail();
        return;
    }
    turn = glm::normalize(turn);
}
void read(Reader& in, Roster& roster) {
    roster.clock_ms = in.get<std::uint32_t>();
    roster.conditions = in.get_conditions();
    const std::size_t count = in.get<std::uint8_t>();
    if (count > kMaxPlayers) {
        in.fail();
        return;
    }
    roster.players.resize(count);
    for (RosterEntry& player : roster.players) {
        player.id = in.get<std::uint16_t>();
        player.profile = in.get_profile();
        player.best_score = in.get<std::uint16_t>();
    }
}
void read(Reader& in, Say& say) {
    say.serial = in.get<std::uint16_t>();
    say.kind = in.get_enum(Say::Kind::kLanding);
    say.score = in.get<std::uint16_t>();
    say.text = in.get_text(kMaxTextBytes);
}
void read(Reader& in, Heard& heard) {
    heard.serial = in.get<std::uint16_t>();
}
void read(Reader& in, Event& event) {
    event.number = in.get<std::uint32_t>();
    event.kind = in.get_enum(Event::Kind::kLanding);
    event.player = in.get<std::uint16_t>();
    event.team = in.get_enum(Team::kRed);
    event.score = in.get<std::uint16_t>();
    event.name = in.get_text(kMaxNameBytes);
    event.text = in.get_text(kMaxTextBytes);
}
void read(Reader& in, Acknowledge& acknowledge) {
    acknowledge.number = in.get<std::uint32_t>();
}
void read(Reader& /*in*/, Bye& /*bye*/) {}
void read(Reader& in, Beacon& beacon) {
    beacon.token = in.get<std::uint32_t>();
    beacon.port = in.get<std::uint16_t>();
    beacon.players = in.get<std::uint8_t>();
    beacon.name = in.get_text(kMaxNameBytes);
}
void read(Reader& in, Voice& voice) {
    voice.player = in.get<std::uint16_t>();
    voice.channel = in.get<std::uint8_t>();
    voice.burst = in.get<std::uint16_t>();
    voice.sequence = in.get<std::uint16_t>();
    voice.last = in.get<std::uint8_t>() != 0;
    voice.predictor = static_cast<std::int16_t>(in.get<std::uint16_t>());
    voice.step_index = in.get<std::uint8_t>();
    for (std::uint8_t& each : voice.samples) {
        each = in.get<std::uint8_t>();
    }
    if (voice.channel >= kRadioOff || voice.step_index > kMostVoiceStep) {
        in.fail();
    }
}

bool has_header(std::span<const std::uint8_t> bytes) {
    return bytes.size() >= kHeaderBytes && bytes.size() <= kMaxDatagramBytes && bytes[0] == kMagic[0] &&
           bytes[1] == kMagic[1];
}

template <std::size_t kType = 0>
std::optional<Message> read_type(std::size_t type, std::span<const std::uint8_t> body) {
    if constexpr (kType < std::variant_size_v<Message>) {
        if (type != kType) {
            return read_type<kType + 1>(type, body);
        }
        std::variant_alternative_t<kType, Message> message;
        Reader in(body);
        read(in, message);
        return in.whole() ? std::optional<Message>(std::move(message)) : std::nullopt;
    } else {
        return std::nullopt;
    }
}

} // namespace

Bytes encode(const Message& message) {
    Writer out(message.index());
    std::visit([&out](const auto& each) { write(out, each); }, message);
    return out.take();
}

std::optional<Message> decode(std::span<const std::uint8_t> bytes) {
    if (!has_header(bytes) || (bytes[kVersionAt] != kProtocolVersion && bytes[kTypeAt] != kRejectType)) {
        return std::nullopt;
    }
    return read_type(bytes[kTypeAt], bytes.subspan(kHeaderBytes));
}

bool is_other_version(std::span<const std::uint8_t> bytes) {
    return has_header(bytes) && bytes[kVersionAt] != kProtocolVersion;
}

std::string cleaned(std::string_view text, std::size_t most) {
    std::string result;
    for (const char each : text) {
        if (each >= ' ' && each <= '~' && (each != ' ' || !result.empty()) && result.size() < most) {
            result.push_back(each);
        }
    }
    while (!result.empty() && result.back() == ' ') {
        result.pop_back();
    }
    return result;
}

} // namespace circuit::net

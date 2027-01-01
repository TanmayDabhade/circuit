#include "engine/net/nearby_games.h"

#include <algorithm>
#include <optional>

namespace circuit::net {
namespace {

constexpr double kForgetS = 4.0; ///< Three beacons lost in a row.
constexpr std::size_t kMostGames = 8;

} // namespace

void NearbyGames::hear(const Address& from, std::span<const std::uint8_t> bytes, double now_s) {
    const auto message = decode(bytes);
    const Beacon* const beacon = message ? std::get_if<Beacon>(&*message) : nullptr;
    if (beacon == nullptr) {
        return;
    }
    // A computer with two networks is heard twice.
    const auto known =
        std::ranges::find_if(games_, [&](const Game& each) { return each.beacon.token == beacon->token; });
    if (known != games_.end()) {
        *known = {known->address, *beacon, now_s};
    } else if (games_.size() < kMostGames) {
        games_.push_back({{from.ip, beacon->port}, *beacon, now_s});
    }
}

const std::vector<NearbyGames::Game>& NearbyGames::games(double now_s) {
    std::erase_if(games_, [now_s](const Game& each) { return now_s - each.heard_s > kForgetS; });
    return games_;
}

} // namespace circuit::net

#pragma once

#include "engine/net/address.h"
#include "engine/net/protocol.h"

#include <cstdint>
#include <span>
#include <vector>

namespace circuit::net {

/// Games that announce themselves in the local network.
class NearbyGames {
public:
    struct Game {
        Address address;
        Beacon beacon;
        double heard_s = 0.0;
    };

    void hear(const Address& from, std::span<const std::uint8_t> bytes, double now_s);
    /// Those heard lately, in the order in which they were found.
    const std::vector<Game>& games(double now_s);

private:
    std::vector<Game> games_;
};

} // namespace circuit::net

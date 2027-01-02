#pragma once

#include "engine/net/address.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::net {

/// What a friend needs to join a game. It contains the host's addresses, so it is for friends only.
struct Invitation {
    std::uint32_t token = 0; ///< Nobody can join without it.
    std::uint16_t port = kDefaultPort;
    std::uint32_t home_ip = 0;   ///< In the host's own network.
    std::uint32_t public_ip = 0; ///< On the internet; 0 if it is not known.
    std::uint16_t public_port = 0;

    bool operator==(const Invitation&) const = default;
    /// The addresses to try, all at once: who is at home with the host may not reach the public one.
    std::vector<Address> addresses() const;
};

/// Groups of five letters and digits, 20 digits, or 29 with a public address. Without I, L, O and U, which
/// are misread.
std::string code_of(const Invitation& invitation);
/// Forgives lower case, blanks and dashes, and I, L and O for the digits they look like. Nothing for a code
/// with a mistake in it.
std::optional<Invitation> invitation_from_code(std::string_view code);

} // namespace circuit::net

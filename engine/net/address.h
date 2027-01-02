#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace circuit::net {

/// Where a datagram comes from or goes to. IPv4 only.
struct Address {
    std::uint32_t ip = 0; ///< 127.0.0.1 is 0x7F000001.
    std::uint16_t port = 0;

    bool operator==(const Address&) const = default;
};

inline constexpr std::uint32_t kLoopbackIp = 0x7F000001;
inline constexpr std::uint16_t kDefaultPort = 47800;

/// "192.168.1.20:47800"
std::string to_string(const Address& address);
/// Reads numbers only and looks no names up. Without a port it is the default one.
std::optional<Address> address_from_text(std::string_view text);
/// Whether only computers in the same home or company can reach it: private, shared by a provider, or local.
bool is_private(std::uint32_t ip);

} // namespace circuit::net

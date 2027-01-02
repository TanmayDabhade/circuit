#include "engine/net/address.h"

#include <charconv>
#include <format>

namespace circuit::net {
namespace {

std::optional<std::uint32_t> number(std::string_view text, std::uint32_t most) {
    std::uint32_t value = 0;
    const auto [stop, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || error != std::errc() || stop != text.data() + text.size() || value > most) {
        return std::nullopt;
    }
    return value;
}

} // namespace

std::string to_string(const Address& address) {
    return std::format("{}.{}.{}.{}:{}", address.ip >> 24U, (address.ip >> 16U) & 255U,
                       (address.ip >> 8U) & 255U, address.ip & 255U, address.port);
}

std::optional<Address> address_from_text(std::string_view text) {
    Address result{0, kDefaultPort};
    if (const auto colon = text.find(':'); colon != std::string_view::npos) {
        const auto port = number(text.substr(colon + 1), 65535);
        if (!port || *port == 0) {
            return std::nullopt;
        }
        result.port = static_cast<std::uint16_t>(*port);
        text = text.substr(0, colon);
    }
    for (int part = 0; part < 4; ++part) {
        const auto dot = text.find('.');
        if ((dot == std::string_view::npos) != (part == 3)) {
            return std::nullopt;
        }
        const auto value = number(text.substr(0, dot), 255);
        if (!value) {
            return std::nullopt;
        }
        result.ip = (result.ip << 8U) | *value;
        text = part == 3 ? std::string_view{} : text.substr(dot + 1);
    }
    return result;
}

bool is_private(std::uint32_t ip) {
    const auto within = [ip](std::uint32_t network, std::uint32_t bits) {
        return (ip >> (32U - bits)) == (network >> (32U - bits));
    };
    // RFC 1918, RFC 6598 (shared by a provider's customers), RFC 3927 (self-assigned) and loopback.
    return within(0x0A000000, 8) || within(0xAC100000, 12) || within(0xC0A80000, 16) ||
           within(0x64400000, 10) || within(0xA9FE0000, 16) || within(0x7F000000, 8) || ip == 0;
}

} // namespace circuit::net

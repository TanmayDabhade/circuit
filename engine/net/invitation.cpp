#include "engine/net/invitation.h"

#include "engine/net/protocol.h"

#include <cctype>
#include <cstddef>
#include <span>

namespace circuit::net {
namespace {

// Crockford's base 32.
constexpr std::string_view kDigits = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
constexpr std::size_t kGroup = 5;
// Token, port and address, then perhaps the public address and port, and 16 bits of check.
constexpr std::size_t kHomeBytes = 12;
constexpr std::size_t kPublicBytes = 18;

/// CRC-16/CCITT, begun with the version of the protocol: a code of another version reads as a mistake.
std::uint16_t check(std::span<const std::uint8_t> bytes) {
    std::uint16_t crc = kProtocolVersion;
    for (const std::uint8_t byte : bytes) {
        crc = static_cast<std::uint16_t>(crc ^ (byte << 8U));
        for (int bit = 0; bit < 8; ++bit) {
            const bool carry = (crc & 0x8000U) != 0;
            crc = static_cast<std::uint16_t>(crc << 1U);
            crc = static_cast<std::uint16_t>(carry ? crc ^ 0x1021U : crc);
        }
    }
    return crc;
}

void put(Bytes& bytes, std::uint32_t value, int count) {
    for (int i = count - 1; i >= 0; --i) {
        bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    }
}

std::uint32_t get(std::span<const std::uint8_t> bytes, std::size_t at, std::size_t count) {
    std::uint32_t value = 0;
    for (const std::uint8_t byte : bytes.subspan(at, count)) {
        value = (value << 8U) | byte;
    }
    return value;
}

} // namespace

std::vector<Address> Invitation::addresses() const {
    std::vector<Address> result;
    if (home_ip != 0) {
        result.push_back({home_ip, port});
    }
    if (public_ip != 0) {
        result.push_back({public_ip, public_port});
    }
    return result;
}

std::string code_of(const Invitation& invitation) {
    Bytes bytes;
    put(bytes, invitation.token, 4);
    put(bytes, invitation.port, 2);
    put(bytes, invitation.home_ip, 4);
    if (invitation.public_ip != 0) {
        put(bytes, invitation.public_ip, 4);
        put(bytes, invitation.public_port, 2);
    }
    put(bytes, check(bytes), 2);
    std::string code;
    std::uint32_t bits = 0;
    int held = 0;
    std::size_t digits = 0;
    const auto add = [&](std::uint32_t digit) {
        if (digits != 0 && digits % kGroup == 0) {
            code.push_back('-');
        }
        code.push_back(kDigits[digit & 31U]);
        ++digits;
    };
    for (const std::uint8_t byte : bytes) {
        bits = (bits << 8U) | byte;
        held += 8;
        while (held >= 5) {
            held -= 5;
            add(bits >> held);
        }
    }
    if (held > 0) {
        add(bits << (5 - held));
    }
    return code;
}

std::optional<Invitation> invitation_from_code(std::string_view code) {
    Bytes bytes;
    std::uint32_t bits = 0;
    int held = 0;
    for (const char each : code) {
        const auto letter = static_cast<unsigned char>(each);
        if (std::isspace(letter) != 0 || each == '-') {
            continue;
        }
        char digit = static_cast<char>(std::toupper(letter));
        digit = digit == 'O' ? '0' : digit == 'I' || digit == 'L' ? '1' : digit;
        const auto value = kDigits.find(digit);
        if (value == std::string_view::npos || bytes.size() > kPublicBytes) {
            return std::nullopt;
        }
        bits = (bits << 5U) | static_cast<std::uint32_t>(value);
        held += 5;
        if (held >= 8) {
            held -= 8;
            bytes.push_back(static_cast<std::uint8_t>(bits >> held));
        }
    }
    const bool open = bytes.size() == kPublicBytes;
    // What is left over are filling bits, fewer than a digit has, and zero.
    if ((!open && bytes.size() != kHomeBytes) || held >= 5 || (bits & ((1U << held) - 1U)) != 0) {
        return std::nullopt;
    }
    const std::span<const std::uint8_t> all(bytes);
    if (check(all.first(all.size() - 2)) != get(all, all.size() - 2, 2)) {
        return std::nullopt;
    }
    Invitation result;
    result.token = get(all, 0, 4);
    result.port = static_cast<std::uint16_t>(get(all, 4, 2));
    result.home_ip = get(all, 6, 4);
    if (open) {
        result.public_ip = get(all, 10, 4);
        result.public_port = static_cast<std::uint16_t>(get(all, 14, 2));
    }
    return result.addresses().empty() ? std::nullopt : std::optional(result);
}

} // namespace circuit::net

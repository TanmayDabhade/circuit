#pragma once

#include "engine/core/result.h"
#include "engine/net/address.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace circuit::net {

/// Sends and receives datagrams without waiting. Use from one thread at a time.
class UdpSocket {
public:
    /// On `port` of this computer, or on any free one for 0.
    static core::Result<UdpSocket> open(std::uint16_t port);
    /// On a port that several programs on this computer may listen to, for broadcasts.
    static core::Result<UdpSocket> open_shared(std::uint16_t port);

    UdpSocket(UdpSocket&&) noexcept;
    UdpSocket& operator=(UdpSocket&&) noexcept;
    ~UdpSocket();

    std::uint16_t port() const;
    /// A datagram that cannot be sent is lost, as others are on the way.
    void send(const Address& to, std::span<const std::uint8_t> bytes) const;
    struct Received {
        Address from;
        std::size_t size = 0;
    };
    /// The next datagram, if one has arrived.
    std::optional<Received> receive(std::span<std::uint8_t> buffer) const;
    /// Returns when something has arrived, or after `most`.
    void wait(std::chrono::milliseconds most) const;

private:
    struct Impl;
    explicit UdpSocket(std::unique_ptr<Impl> impl);
    static core::Result<UdpSocket> open(std::uint16_t port, bool shared);
    std::unique_ptr<Impl> impl_;
};

/// This computer's address in its own network; 0 without one. Sends nothing.
std::uint32_t home_ip();

} // namespace circuit::net

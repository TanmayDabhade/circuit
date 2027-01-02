#include "engine/net/udp_socket.h"

#include "engine/net/system_socket.h"

#include <format>
#include <utility>

namespace circuit::net {
namespace {

using namespace system;

void switch_on(Handle handle, int option) {
    const int on = 1;
    // Without it broadcasts do not work, and the rest still does.
    static_cast<void>(setsockopt(handle, SOL_SOCKET, option, reinterpret_cast<const char*>(&on), sizeof(on)));
}

} // namespace

struct UdpSocket::Impl {
    explicit Impl(Handle opened) : socket(opened) {}
    Socket socket;
};

UdpSocket::UdpSocket(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
UdpSocket::UdpSocket(UdpSocket&&) noexcept = default;
UdpSocket& UdpSocket::operator=(UdpSocket&&) noexcept = default;
UdpSocket::~UdpSocket() = default;

core::Result<UdpSocket> UdpSocket::open(std::uint16_t port) {
    return open(port, false);
}

core::Result<UdpSocket> UdpSocket::open_shared(std::uint16_t port) {
    return open(port, true);
}

core::Result<UdpSocket> UdpSocket::open(std::uint16_t port, bool shared) {
    if (!system_ready()) {
        return core::Error{"The network of this computer is not available"};
    }
    auto impl = std::make_unique<Impl>(::socket(AF_INET, SOCK_DGRAM, 0));
    if (!impl->socket.good()) {
        return core::Error{std::format("Could not open a network socket: {}", last_error())};
    }
    switch_on(impl->socket.get(), SO_BROADCAST);
    if (shared) {
        switch_on(impl->socket.get(), SO_REUSEADDR);
#ifdef SO_REUSEPORT
        switch_on(impl->socket.get(), SO_REUSEPORT);
#endif
    }
    const sockaddr_in any = to_system({INADDR_ANY, port});
    if (::bind(impl->socket.get(), general(any), sizeof(any)) != 0 || !make_unblocking(impl->socket.get())) {
        return core::Error{std::format("Could not use network port {}: {}", port, last_error())};
    }
    return UdpSocket(std::move(impl));
}

std::uint16_t UdpSocket::port() const {
    return own_address(impl_->socket.get()).port;
}

void UdpSocket::send(const Address& to, std::span<const std::uint8_t> bytes) const {
    const sockaddr_in address = to_system(to);
    static_cast<void>(::sendto(impl_->socket.get(), reinterpret_cast<const char*>(bytes.data()),
                               static_cast<Length>(bytes.size()), 0, general(address), sizeof(address)));
}

std::optional<UdpSocket::Received> UdpSocket::receive(std::span<std::uint8_t> buffer) const {
    // Errors of earlier sends are not ours, but there is an end to them.
    for (int attempt = 0; attempt < 64; ++attempt) {
        sockaddr_in from{};
        Length size = sizeof(from);
        const auto count = ::recvfrom(impl_->socket.get(), reinterpret_cast<char*>(buffer.data()),
                                      static_cast<Length>(buffer.size()), 0, general(from), &size);
        if (count >= 0) {
            return Received{from_system(from), static_cast<std::size_t>(count)};
        }
        if (!worth_another_try()) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

void UdpSocket::wait(std::chrono::milliseconds most) const {
    static_cast<void>(wait_for(impl_->socket.get(), false, static_cast<int>(most.count())));
}

std::uint32_t home_ip() {
    if (!system_ready()) {
        return 0;
    }
    const Socket socket(::socket(AF_INET, SOCK_DGRAM, 0));
    if (!socket.good()) {
        return 0;
    }
    // For datagrams this only chooses the way. 192.0.2.1 is reserved for documentation: nobody is there.
    const sockaddr_in far_away = to_system({0xC0000201, 9});
    const bool found = ::connect(socket.get(), general(far_away), sizeof(far_away)) == 0;
    const std::uint32_t ip = found ? own_address(socket.get()).ip : 0;
    return ip;
}

} // namespace circuit::net

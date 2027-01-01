#include "engine/net/udp_socket.h"

#include <array>
#include <format>
#include <utility>

#ifdef _WIN32
#include <winsock2.h>
// After winsock2.h.
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <system_error>
#include <unistd.h>
#endif

namespace circuit::net {
namespace {

#ifdef _WIN32
using Handle = SOCKET;
using Length = int;
constexpr Handle kNone = INVALID_SOCKET;

/// Windows wants to be asked before the first socket.
bool system_ready() {
    static const bool ready = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return ready;
}
void close_handle(Handle handle) {
    closesocket(handle);
}
bool make_unblocking(Handle handle) {
    u_long on = 1;
    return ioctlsocket(handle, FIONBIO, &on) == 0;
}
std::string last_error() {
    return std::format("Windows error {}", WSAGetLastError());
}
/// Somebody we sent to is not there. Windows reports it on the next receive.
bool worth_another_try() {
    const int error = WSAGetLastError();
    return error == WSAECONNRESET || error == WSAENETRESET || error == WSAEMSGSIZE;
}
#else
using Handle = int;
using Length = socklen_t;
constexpr Handle kNone = -1;

bool system_ready() {
    return true;
}
void close_handle(Handle handle) {
    ::close(handle);
}
bool make_unblocking(Handle handle) {
    const int flags = fcntl(handle, F_GETFL, 0);
    return flags >= 0 && fcntl(handle, F_SETFL, flags | O_NONBLOCK) == 0;
}
std::string last_error() {
    return std::system_category().message(errno);
}
bool worth_another_try() {
    return errno == ECONNREFUSED || errno == EINTR;
}
#endif

sockaddr_in to_system(const Address& address) {
    sockaddr_in result{};
    result.sin_family = AF_INET;
    result.sin_port = htons(address.port);
    result.sin_addr.s_addr = htonl(address.ip);
    return result;
}

Address from_system(const sockaddr_in& address) {
    return {ntohl(address.sin_addr.s_addr), ntohs(address.sin_port)};
}

/// The system's functions take every kind of address through this type.
const sockaddr* general(const sockaddr_in& address) {
    return reinterpret_cast<const sockaddr*>(&address);
}
sockaddr* general(sockaddr_in& address) {
    return reinterpret_cast<sockaddr*>(&address);
}

Address own_address(Handle handle) {
    sockaddr_in address{};
    Length size = sizeof(address);
    return getsockname(handle, general(address), &size) == 0 ? from_system(address) : Address{};
}

void switch_on(Handle handle, int option) {
    const int on = 1;
    // Without it broadcasts do not work, and the rest still does.
    static_cast<void>(setsockopt(handle, SOL_SOCKET, option, reinterpret_cast<const char*>(&on), sizeof(on)));
}

} // namespace

struct UdpSocket::Impl {
    explicit Impl(Handle opened) : handle(opened) {}
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    ~Impl() {
        if (handle != kNone) {
            close_handle(handle);
        }
    }
    Handle handle;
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
    if (impl->handle == kNone) {
        return core::Error{std::format("Could not open a network socket: {}", last_error())};
    }
    switch_on(impl->handle, SO_BROADCAST);
    if (shared) {
        switch_on(impl->handle, SO_REUSEADDR);
#ifdef SO_REUSEPORT
        switch_on(impl->handle, SO_REUSEPORT);
#endif
    }
    const sockaddr_in any = to_system({INADDR_ANY, port});
    if (::bind(impl->handle, general(any), sizeof(any)) != 0 || !make_unblocking(impl->handle)) {
        return core::Error{std::format("Could not use network port {}: {}", port, last_error())};
    }
    return UdpSocket(std::move(impl));
}

std::uint16_t UdpSocket::port() const {
    return own_address(impl_->handle).port;
}

void UdpSocket::send(const Address& to, std::span<const std::uint8_t> bytes) const {
    const sockaddr_in address = to_system(to);
    static_cast<void>(::sendto(impl_->handle, reinterpret_cast<const char*>(bytes.data()),
                               static_cast<Length>(bytes.size()), 0, general(address), sizeof(address)));
}

std::optional<UdpSocket::Received> UdpSocket::receive(std::span<std::uint8_t> buffer) const {
    // Errors of earlier sends are not ours, but there is an end to them.
    for (int attempt = 0; attempt < 64; ++attempt) {
        sockaddr_in from{};
        Length size = sizeof(from);
        const auto count = ::recvfrom(impl_->handle, reinterpret_cast<char*>(buffer.data()),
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
    fd_set waiting;
    FD_ZERO(&waiting);
    FD_SET(impl_->handle, &waiting);
    timeval time{};
    time.tv_sec = static_cast<decltype(time.tv_sec)>(most.count() / 1000);
    time.tv_usec = static_cast<decltype(time.tv_usec)>(most.count() % 1000 * 1000);
#ifdef _WIN32
    constexpr int highest = 0; // Windows does not read it.
#else
    const int highest = impl_->handle + 1;
#endif
    static_cast<void>(::select(highest, &waiting, nullptr, nullptr, &time));
}

std::uint32_t home_ip() {
    if (!system_ready()) {
        return 0;
    }
    const Handle handle = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (handle == kNone) {
        return 0;
    }
    // For datagrams this only chooses the way. 192.0.2.1 is reserved for documentation: nobody is there.
    const sockaddr_in far_away = to_system({0xC0000201, 9});
    const bool found = ::connect(handle, general(far_away), sizeof(far_away)) == 0;
    const std::uint32_t ip = found ? own_address(handle).ip : 0;
    close_handle(handle);
    return ip;
}

} // namespace circuit::net

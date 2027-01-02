#pragma once

#include "engine/net/address.h"

#include <format>
#include <string>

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

/// The differences between the sockets of Windows and of the others. For the files of engine/net only.
namespace circuit::net::system {

#ifdef _WIN32
using Handle = SOCKET;
using Length = int;
constexpr Handle kNone = INVALID_SOCKET;

/// Windows wants to be asked before the first socket.
inline bool system_ready() {
    static const bool ready = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return ready;
}
inline void close_handle(Handle handle) {
    closesocket(handle);
}
inline bool make_unblocking(Handle handle) {
    u_long on = 1;
    return ioctlsocket(handle, FIONBIO, &on) == 0;
}
inline std::string last_error() {
    return std::format("Windows error {}", WSAGetLastError());
}
/// Somebody we sent to is not there. Windows reports it on the next receive.
inline bool worth_another_try() {
    const int error = WSAGetLastError();
    return error == WSAECONNRESET || error == WSAENETRESET || error == WSAEMSGSIZE;
}
#else
using Handle = int;
using Length = socklen_t;
constexpr Handle kNone = -1;

inline bool system_ready() {
    return true;
}
inline void close_handle(Handle handle) {
    ::close(handle);
}
inline bool make_unblocking(Handle handle) {
    const int flags = fcntl(handle, F_GETFL, 0);
    return flags >= 0 && fcntl(handle, F_SETFL, flags | O_NONBLOCK) == 0;
}
inline std::string last_error() {
    return std::system_category().message(errno);
}
inline bool worth_another_try() {
    return errno == ECONNREFUSED || errno == EINTR;
}
#endif

inline sockaddr_in to_system(const Address& address) {
    sockaddr_in result{};
    result.sin_family = AF_INET;
    result.sin_port = htons(address.port);
    result.sin_addr.s_addr = htonl(address.ip);
    return result;
}

inline Address from_system(const sockaddr_in& address) {
    return {ntohl(address.sin_addr.s_addr), ntohs(address.sin_port)};
}

/// The system's functions take every kind of address through this type.
inline const sockaddr* general(const sockaddr_in& address) {
    return reinterpret_cast<const sockaddr*>(&address);
}
inline sockaddr* general(sockaddr_in& address) {
    return reinterpret_cast<sockaddr*>(&address);
}

inline Address own_address(Handle handle) {
    sockaddr_in address{};
    Length size = sizeof(address);
    return getsockname(handle, general(address), &size) == 0 ? from_system(address) : Address{};
}

/// A socket that closes itself.
class Socket {
public:
    explicit Socket(Handle handle) : handle_(handle) {}
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    ~Socket() {
        if (handle_ != kNone) {
            close_handle(handle_);
        }
    }
    Handle get() const { return handle_; }
    bool good() const { return handle_ != kNone; }

private:
    Handle handle_;
};

/// Waits until something can be read, or written. False after `most_ms`.
inline bool wait_for(Handle handle, bool to_write, int most_ms) {
    fd_set waiting;
    FD_ZERO(&waiting);
    FD_SET(handle, &waiting);
    timeval time{};
    time.tv_sec = static_cast<decltype(time.tv_sec)>(most_ms / 1000);
    time.tv_usec = static_cast<decltype(time.tv_usec)>(most_ms % 1000 * 1000);
#ifdef _WIN32
    constexpr int highest = 0; // Windows does not read it.
#else
    const int highest = handle + 1;
#endif
    return ::select(highest, to_write ? nullptr : &waiting, to_write ? &waiting : nullptr, nullptr, &time) >
           0;
}

} // namespace circuit::net::system

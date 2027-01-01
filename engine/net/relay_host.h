#pragma once

#include "engine/core/result.h"
#include "engine/net/invitation.h"
#include "engine/net/udp_socket.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>

namespace circuit::net {

inline constexpr std::uint16_t kBeaconPort = 47801;

/// A relay with a socket on a thread of its own, so that it serves the others while the host's game loads,
/// is minimized or draws slowly (docs/decisions/0010-multiplayer.md). Destroying it ends the game.
class RelayHost {
public:
    /// On kDefaultPort, or on any port if another game has that one. `name` is shown to others in the local
    /// network if `announced`.
    static core::Result<std::unique_ptr<RelayHost>> start(std::string name, bool announced = true);

    RelayHost(const RelayHost&) = delete;
    RelayHost& operator=(const RelayHost&) = delete;
    ~RelayHost();

    /// For friends in the same network.
    const Invitation& invitation() const { return invitation_; }

private:
    RelayHost(UdpSocket socket, std::string name, bool announced);
    void serve();

    UdpSocket socket_; ///< The thread's alone, as soon as it runs.
    std::string name_;
    bool announced_;
    Invitation invitation_; ///< Never changes.
    std::atomic<bool> stop_{false};
    std::thread thread_; ///< Last, so that it finds the others ready.
};

} // namespace circuit::net

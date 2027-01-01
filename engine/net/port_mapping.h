#pragma once

#include "engine/net/address.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace circuit::net {

/// Asks the router of a home to pass datagrams from the internet on to this computer, as friends elsewhere
/// need: by UPnP, and else by NAT-PMP. Many routers do it, some have it switched off, and behind a provider
/// who shares addresses it cannot work. Runs on a thread of its own, because routers take seconds to answer
/// (docs/decisions/0010-multiplayer.md). Destroying it closes the port again.
class PortMapping {
public:
    enum class State { kAsking, kOpen, kRefused };

    /// Where to look for routers. Tests have their own.
    struct Routers {
        Address upnp_search; ///< A multicast address that all of them listen to.
        std::vector<Address> nat_pmp;
    };
    /// The usual places, seen from a computer with this address.
    static Routers usual(std::uint32_t home_ip);

    PortMapping(std::uint16_t port, std::uint32_t home_ip, Routers routers);
    PortMapping(const PortMapping&) = delete;
    PortMapping& operator=(const PortMapping&) = delete;
    ~PortMapping();

    State state() const { return state_; }
    /// Where friends reach this computer, once it is kOpen.
    std::optional<Address> address() const;

private:
    void run();
    bool open_by_upnp();
    bool open_by_nat_pmp();
    void close_again();
    bool add_upnp_port();
    /// What the service answers to an order; empty for an error.
    std::string order(std::string_view action, std::string_view arguments,
                      bool even_if_stopped = false) const;
    bool pause(double seconds) const; ///< False if it was interrupted.
    void found(const Address& address);

    /// Where a router takes its orders.
    struct Service {
        Address router;
        std::string path;
        std::string type;
    };
    std::uint16_t port_;
    std::uint32_t home_ip_;
    Routers routers_;
    std::atomic<State> state_{State::kAsking};
    std::atomic<bool> stop_{false};
    mutable std::mutex mutex_; ///< Of address_.
    std::optional<Address> address_;
    // The thread's alone.
    std::optional<Service> service_;
    std::uint16_t opened_port_ = 0; ///< By UPnP, seen from the internet.
    std::optional<Address> pmp_router_;
    std::thread thread_; ///< Last, so that it finds the others ready.
};

// What routers say, for tests.

/// Where a router describes itself, from its answer to a search: "http://192.168.1.1:5000/root.xml". Only an
/// address, no name, and only at the one that answered.
struct Location {
    Address server;
    std::string path;
    bool operator==(const Location&) const = default;
};
std::optional<Location> location_from_answer(std::string_view answer, std::uint32_t from_ip);
/// The type and the path of the service that opens ports, from that description.
struct PortService {
    std::string type;
    std::string path;
    bool operator==(const PortService&) const = default;
};
std::optional<PortService> port_service(std::string_view description);
/// The text between <name> and </name>, whatever stands before the name's colon. Empty if there is none.
std::string_view element(std::string_view xml, std::string_view name);

} // namespace circuit::net

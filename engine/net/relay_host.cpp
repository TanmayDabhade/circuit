#include "engine/net/relay_host.h"

#include "engine/net/relay.h"

#include <array>
#include <chrono>
#include <random>
#include <span>
#include <utility>
#include <vector>

namespace circuit::net {
namespace {

using Clock = std::chrono::steady_clock;

constexpr std::chrono::milliseconds kLongestWait{20};
constexpr double kBeaconEveryS = 1.0;
constexpr std::uint32_t kEverybodyIp = 0xFFFFFFFF;

} // namespace

core::Result<std::unique_ptr<RelayHost>> RelayHost::start(std::string name, bool announced) {
    auto socket = UdpSocket::open(kDefaultPort);
    if (!socket) {
        socket = UdpSocket::open(0);
    }
    if (!socket) {
        return socket.error();
    }
    return std::unique_ptr<RelayHost>(new RelayHost(std::move(socket).value(), std::move(name), announced));
}

RelayHost::RelayHost(UdpSocket socket, std::string name, bool announced)
    : socket_(std::move(socket)), name_(std::move(name)), announced_(announced),
      invitation_{std::random_device{}(), socket_.port(), home_ip()}, thread_([this] { serve(); }) {}

RelayHost::~RelayHost() {
    stop_ = true;
    thread_.join();
}

void RelayHost::serve() {
    const Clock::time_point began = Clock::now();
    const auto now_s = [began] { return std::chrono::duration<double>(Clock::now() - began).count(); };
    Relay relay(invitation_.token, 0.0);
    std::vector<Datagram> out;
    const auto send = [&] {
        for (const Datagram& each : out) {
            socket_.send(each.to, each.bytes);
        }
        out.clear();
    };
    std::array<std::uint8_t, 2048> buffer{};
    double beacon_s = -kBeaconEveryS;
    while (!stop_) {
        socket_.wait(kLongestWait);
        // Not for ever, should somebody send without end.
        for (int i = 0; i < 1000; ++i) {
            const auto received = socket_.receive(buffer);
            if (!received) {
                break;
            }
            relay.receive(received->from, std::span(buffer).first(received->size), now_s(), out);
            send();
        }
        relay.tick(now_s(), out);
        send();
        if (announced_ && now_s() - beacon_s >= kBeaconEveryS) {
            beacon_s = now_s();
            const Bytes beacon = encode(Beacon{invitation_.token, invitation_.port,
                                               static_cast<std::uint8_t>(relay.player_count()), name_});
            socket_.send({kEverybodyIp, kBeaconPort}, beacon);
        }
    }
    relay.close(out);
    send();
}

} // namespace circuit::net

#include "engine/net/http.h"
#include "engine/net/port_mapping.h"
#include "engine/net/system_socket.h"
#include "engine/net/udp_socket.h"

#include <array>
#include <atomic>
#include <catch_amalgamated.hpp>
#include <chrono>
#include <format>
#include <string>
#include <thread>
#include <vector>

using namespace circuit;
using namespace circuit::net;

namespace {

constexpr std::uint32_t kPublicIp = 0xCB007107; // 203.0.113.7, kept for documentation by RFC 5737.

/// A router on this computer's loopback that knows UPnP or NAT-PMP, or neither.
class FakeRouter {
public:
    enum class Knows { kNothing, kUpnp, kNatPmp };
    FakeRouter(Knows knows, std::string public_ip)
        : knows_(knows), public_ip_(std::move(public_ip)), udp_(UdpSocket::open(0).value()),
          tcp_(::socket(AF_INET, SOCK_STREAM, 0)) {
        const sockaddr_in any = system::to_system({kLoopbackIp, 0});
        REQUIRE(::bind(tcp_.get(), system::general(any), sizeof(any)) == 0);
        REQUIRE(::listen(tcp_.get(), 4) == 0);
        web_port_ = system::own_address(tcp_.get()).port;
        thread_ = std::thread([this] { serve(); });
    }
    FakeRouter(const FakeRouter&) = delete;
    FakeRouter& operator=(const FakeRouter&) = delete;
    ~FakeRouter() { stop(); }
    void stop() {
        stop_ = true;
        if (thread_.joinable()) {
            thread_.join();
        }
    }
    PortMapping::Routers routers() const {
        const Address here{kLoopbackIp, udp_.port()};
        return {here, {here}};
    }
    /// What it was told, after stop().
    const std::vector<std::string>& orders() const { return orders_; }

private:
    void serve() {
        while (!stop_) {
            std::array<std::uint8_t, 2048> buffer{};
            if (const auto received = udp_.receive(buffer)) {
                answer(received->from, {buffer.data(), received->size});
            }
            if (system::wait_for(tcp_.get(), false, 5)) {
                const system::Socket visitor(::accept(tcp_.get(), nullptr, nullptr));
                if (visitor.good()) {
                    serve_web(visitor.get());
                }
            }
        }
    }
    void answer(const Address& to, std::span<const std::uint8_t> bytes) {
        const bool search = bytes[0] == 'M';
        if (knows_ == Knows::kUpnp && search) {
            const std::string text = std::format(
                "HTTP/1.1 200 OK\r\nST: upnp:rootdevice\r\nLocation: http://127.0.0.1:{}/root.xml\r\n\r\n",
                web_port_);
            udp_.send(to, std::vector<std::uint8_t>(text.begin(), text.end()));
        } else if (knows_ == Knows::kNatPmp && !search && bytes.size() == 2) {
            udp_.send(to, std::array<std::uint8_t, 12>{0, 128, 0, 0, 0, 0, 0, 9, 203, 0, 113, 7});
        } else if (knows_ == Knows::kNatPmp && !search) {
            orders_.push_back(bytes[11] == 0 && bytes[10] == 0 ? "close" : "open");
            // It gives 50000 instead of the wish.
            udp_.send(to, std::array<std::uint8_t, 16>{0, 129, 0, 0, 0, 0, 0, 9, bytes[4], bytes[5], 0xC3,
                                                       0x50, 0, 0, 14, 16});
        }
    }
    void serve_web(system::Handle handle) {
        std::string request;
        std::array<char, 2048> buffer{};
        while (system::wait_for(handle, false, 1000)) {
            const auto count = ::recv(handle, buffer.data(), static_cast<system::Length>(buffer.size()), 0);
            if (count <= 0) {
                return;
            }
            request.append(buffer.data(), static_cast<std::size_t>(count));
            if (request.starts_with("GET") ? request.ends_with("\r\n\r\n")
                                           : request.find("</s:Envelope>") != std::string::npos) {
                break;
            }
        }
        std::string body;
        if (request.starts_with("GET /root.xml ")) {
            body = "<root><service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>"
                   "<controlURL>/ctl/IPConn</controlURL></service></root>";
        } else if (request.find("#AddPortMapping\"") != std::string::npos) {
            orders_.push_back(std::format("open {} for {}", element(request, "NewExternalPort"),
                                          element(request, "NewInternalClient")));
            // The first port is somebody else's.
            body = orders_.size() == 1 ? "<errorCode>718</errorCode>" : "<u:AddPortMappingResponse/>";
        } else if (request.find("#DeletePortMapping\"") != std::string::npos) {
            orders_.push_back(std::format("close {}", element(request, "NewExternalPort")));
        } else if (request.starts_with("POST /ctl/IPConn ")) {
            body = std::format("<NewExternalIPAddress>{}</NewExternalIPAddress>", public_ip_);
        }
        const std::string text =
            std::format("HTTP/1.1 200 OK\r\nContent-Length: {}\r\n\r\n{}", body.size(), body);
        static_cast<void>(::send(handle, text.data(), static_cast<system::Length>(text.size()), 0));
    }

    Knows knows_;
    std::string public_ip_;
    UdpSocket udp_;
    system::Socket tcp_;
    std::uint16_t web_port_ = 0;
    std::atomic<bool> stop_{false};
    std::vector<std::string> orders_;
    std::thread thread_;
};

/// Waits for the answer. The limit only ends a test that fails: all of it takes at most 5 s by itself.
PortMapping::State outcome(const PortMapping& mapping) {
    for (int i = 0; i < 2000 && mapping.state() == PortMapping::State::kAsking; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return mapping.state();
}

} // namespace

TEST_CASE("A router with UPnP opens a port and closes it again") {
    FakeRouter router(FakeRouter::Knows::kUpnp, "203.0.113.7");
    {
        const PortMapping mapping(47800, 0xC0A80005, router.routers());
        REQUIRE(outcome(mapping) == PortMapping::State::kOpen);
        CHECK(mapping.address() == Address{kPublicIp, 47801});
    }
    router.stop();
    CHECK(router.orders() == std::vector<std::string>{"open 47800 for 192.168.0.5",
                                                      "open 47801 for 192.168.0.5", "close 47801"});
}

TEST_CASE("A router with NAT-PMP opens a port and closes it again") {
    FakeRouter router(FakeRouter::Knows::kNatPmp, "");
    {
        const PortMapping mapping(47800, 0xC0A80005, router.routers());
        REQUIRE(outcome(mapping) == PortMapping::State::kOpen);
        CHECK(mapping.address() == Address{kPublicIp, 50000});
    }
    // The goodbye has no answer to wait for.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    router.stop();
    REQUIRE_FALSE(router.orders().empty());
    CHECK(router.orders().front() == "open");
    CHECK(router.orders().back() == "close");
}

TEST_CASE("A port behind a second router is of no use, and is closed") {
    FakeRouter router(FakeRouter::Knows::kUpnp, "100.64.3.2");
    {
        const PortMapping mapping(47800, 0xC0A80005, router.routers());
        CHECK(outcome(mapping) == PortMapping::State::kRefused);
        CHECK_FALSE(mapping.address());
    }
    router.stop();
    REQUIRE_FALSE(router.orders().empty());
    CHECK(router.orders().back() == "close 47801");
}

TEST_CASE("A router that knows neither leaves the game in its own network") {
    FakeRouter router(FakeRouter::Knows::kNothing, "");
    const PortMapping mapping(47800, 0xC0A80005, router.routers());
    CHECK(outcome(mapping) == PortMapping::State::kRefused);
}

TEST_CASE("The game goes only where a router at home sends it to itself") {
    constexpr std::uint32_t kRouter = 0xC0A80101;
    const auto from = [](std::string_view url, std::uint32_t ip) {
        return location_from_answer(std::format("HTTP/1.1 200 OK\r\nLOCATION: {}\r\nST: x\r\n\r\n", url), ip);
    };
    CHECK(from("http://192.168.1.1:5000/a.xml", kRouter) == Location{{kRouter, 5000}, "/a.xml"});
    CHECK(from("http://192.168.1.1/a.xml", kRouter) == Location{{kRouter, 80}, "/a.xml"});
    CHECK(from("http://192.168.1.1:5000", kRouter) == Location{{kRouter, 5000}, "/"});
    CHECK_FALSE(from("http://192.168.1.2:5000/a.xml", kRouter));
    CHECK_FALSE(from("http://203.0.113.7/a.xml", kPublicIp));
    CHECK_FALSE(from("https://192.168.1.1/a.xml", kRouter));
    CHECK_FALSE(from("http://192.168.1.1/a b", kRouter));
    CHECK_FALSE(location_from_answer("", kRouter));
}

TEST_CASE("The service that opens ports is found in a router's description") {
    const std::string other =
        "<service><serviceType>urn:schemas-upnp-org:service:Layer3Forwarding:1</serviceType>"
        "<controlURL>/no</controlURL></service>";
    const std::string wanted =
        "<service> <serviceType> urn:schemas-upnp-org:service:WANPPPConnection:1 </serviceType>"
        "<controlURL>http://192.168.1.1:5000/yes</controlURL></service>";
    CHECK(port_service(other + wanted) ==
          PortService{"urn:schemas-upnp-org:service:WANPPPConnection:1", "/yes"});
    CHECK_FALSE(port_service(other));
    CHECK_FALSE(port_service("<service><serviceType>urn:x:WANIPConnection:1"));
    CHECK_FALSE(port_service(""));
    CHECK(element("<a><u:Name x=\"1\"> v </u:Name></a>", "Name") == "v");
    CHECK(element("</Name><Names>1</Names>", "Name").empty());
}

TEST_CASE("The body of an HTTP answer is read whole") {
    const std::string ok = "HTTP/1.1 200 OK\r\n";
    CHECK(http_body(ok + "Content-Length: 3\r\n\r\nabcd", false) == "abc");
    CHECK_FALSE(http_body(ok + "Content-Length: 3\r\n\r\nab", true));
    CHECK_FALSE(http_body(ok + "\r\nab", false));
    CHECK(http_body(ok + "\r\nab", true) == "ab");
    CHECK(http_body(ok + "Transfer-Encoding: chunked\r\n\r\n2\r\nab\r\n1\r\nc\r\n0\r\n\r\n", false) == "abc");
    CHECK_FALSE(http_body(ok + "Transfer-Encoding: chunked\r\n\r\n2\r\nab\r\n9\r\nc", false));
    CHECK_FALSE(http_body(ok + "Transfer-Encoding: chunked\r\n\r\nffffffffffffffff\r\n", true));
    CHECK_FALSE(http_body("HTTP/1.1 404 Not Found\r\nContent-Length: 1\r\n\r\na", true));
}

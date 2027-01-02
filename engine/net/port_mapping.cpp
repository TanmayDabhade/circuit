#include "engine/net/port_mapping.h"

#include "engine/core/log.h"
#include "engine/net/http.h"
#include "engine/net/udp_socket.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <format>
#include <utility>

namespace circuit::net {
namespace {

using Clock = std::chrono::steady_clock;

/// So that a router forgets the port soon if the game cannot close it. Renewed after half of it.
constexpr unsigned kLeaseS = 3600;
constexpr int kPortsTried = 4;
constexpr std::uint16_t kSearchPort = 1900;
constexpr std::uint16_t kNatPmpPort = 5351;

std::string lower(std::string_view text) {
    std::string result(text);
    std::ranges::transform(result, result.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return result;
}

std::string ip_text(std::uint32_t ip) {
    const std::string text = to_string({ip, 1});
    return text.substr(0, text.find(':'));
}

std::string_view trimmed(std::string_view text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0) {
        text.remove_prefix(1);
    }
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0) {
        text.remove_suffix(1);
    }
    return text;
}

/// "http://192.168.1.1:5000/root.xml"
std::optional<Location> location_from_url(std::string_view url) {
    constexpr std::string_view kScheme = "http://";
    if (!lower(url.substr(0, kScheme.size())).starts_with(kScheme)) {
        return std::nullopt;
    }
    url.remove_prefix(kScheme.size());
    const auto slash = std::min(url.find('/'), url.size());
    const std::string_view host = url.substr(0, slash);
    auto server = address_from_text(host);
    if (!server) {
        return std::nullopt;
    }
    if (host.find(':') == std::string_view::npos) {
        server->port = 80;
    }
    return Location{*server, slash < url.size() ? std::string(url.substr(slash)) : "/"};
}

std::string get_request(const Location& from) {
    return std::format("GET {} HTTP/1.1\r\nHost: {}\r\nConnection: close\r\n\r\n", from.path,
                       to_string(from.server));
}

/// Nothing that could end a line of a request early.
bool is_plain(std::string_view text) {
    return std::ranges::all_of(text, [](char c) { return c > ' ' && c <= '~' && c != '"' && c != '<'; });
}

} // namespace

std::optional<Location> location_from_answer(std::string_view answer, std::uint32_t from_ip) {
    while (!answer.empty()) {
        const auto end = std::min(answer.find('\n'), answer.size());
        const std::string_view line = trimmed(answer.substr(0, end));
        answer.remove_prefix(std::min(end + 1, answer.size()));
        constexpr std::string_view kName = "location:";
        if (!lower(line.substr(0, kName.size())).starts_with(kName)) {
            continue;
        }
        auto location = location_from_url(trimmed(line.substr(kName.size())));
        // Nobody may send the game anywhere else, and least of all into the internet.
        if (location && location->server.ip == from_ip && is_private(from_ip) && is_plain(location->path)) {
            return location;
        }
        return std::nullopt;
    }
    return std::nullopt;
}

std::string_view element(std::string_view xml, std::string_view name) {
    for (std::size_t at = 0; (at = xml.find(name, at)) != std::string_view::npos; at += name.size()) {
        const std::size_t after = at + name.size();
        const auto bracket = xml.rfind('<', at);
        const std::string_view before =
            bracket == std::string_view::npos ? "/" : xml.substr(bracket + 1, at - bracket - 1);
        const bool opens = before.empty() || (before.back() == ':' && is_plain(before) && before[0] != '/');
        if (!opens || after >= xml.size() || (xml[after] != '>' && xml[after] != ' ')) {
            continue;
        }
        const auto begin = xml.find('>', after);
        const auto end = begin == std::string_view::npos ? begin : xml.find("</", begin);
        return end == std::string_view::npos ? std::string_view{}
                                             : trimmed(xml.substr(begin + 1, end - begin - 1));
    }
    return {};
}

std::optional<PortService> port_service(std::string_view description) {
    constexpr std::string_view kEnd = "</service>";
    while (true) {
        const auto begin = description.find("<service>");
        const auto end = description.find(kEnd, std::min(begin, description.size()));
        if (end == std::string_view::npos) {
            return std::nullopt;
        }
        const std::string_view service = description.substr(begin, end - begin);
        const std::string_view type = element(service, "serviceType");
        std::string_view path = element(service, "controlURL");
        // Some give a whole address, whose server must be the same anyway.
        if (const auto whole = path.find("://"); whole != std::string_view::npos) {
            const auto slash = path.find('/', whole + 3);
            path = slash == std::string_view::npos ? "/" : path.substr(slash);
        }
        const bool opens_ports = type.find(":WANIPConnection:") != std::string_view::npos ||
                                 type.find(":WANPPPConnection:") != std::string_view::npos;
        if (opens_ports && !path.empty() && is_plain(path) && is_plain(type)) {
            return PortService{std::string(type),
                               path.front() == '/' ? std::string(path) : "/" + std::string(path)};
        }
        description.remove_prefix(end + kEnd.size());
    }
}

PortMapping::Routers PortMapping::usual(std::uint32_t home_ip) {
    // NAT-PMP knows no search. At home the router is nearly always the first or the last of 254.
    const std::uint32_t network = home_ip & 0xFFFFFF00U;
    return {{0xEFFFFFFA, kSearchPort}, // 239.255.255.250
            {{network | 1U, kNatPmpPort}, {network | 254U, kNatPmpPort}}};
}

PortMapping::PortMapping(std::uint16_t port, std::uint32_t home_ip, Routers routers)
    : port_(port), home_ip_(home_ip), routers_(std::move(routers)), thread_([this] { run(); }) {}

PortMapping::~PortMapping() {
    stop_ = true;
    thread_.join();
}

std::optional<Address> PortMapping::address() const {
    const std::scoped_lock lock(mutex_);
    return address_;
}

bool PortMapping::pause(double seconds) const {
    const auto end = Clock::now() + std::chrono::duration<double>(seconds);
    while (!stop_ && Clock::now() < end) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return !stop_;
}

void PortMapping::found(const Address& address) {
    {
        const std::scoped_lock lock(mutex_);
        address_ = address;
    }
    state_ = State::kOpen;
}

void PortMapping::run() {
    do {
        const bool open = open_by_upnp() || open_by_nat_pmp();
        if (!open && !stop_) {
            core::log_info("The router did not open a port. Friends elsewhere need it forwarded by hand");
            close_again(); // Some open it, but have no address of their own.
            state_ = State::kRefused;
            return;
        }
    } while (pause(kLeaseS / 2.0));
    close_again();
}

std::string PortMapping::order(std::string_view action, std::string_view arguments,
                               bool even_if_stopped) const {
    if (!service_) {
        return {};
    }
    const std::string body =
        std::format("<?xml version=\"1.0\"?>\r\n"
                    "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
                    "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
                    "<u:{0} xmlns:u=\"{1}\">{2}</u:{0}></s:Body></s:Envelope>\r\n",
                    action, service_->type, arguments);
    const std::string request =
        std::format("POST {} HTTP/1.1\r\nHost: {}\r\nContent-Type: text/xml; charset=\"utf-8\"\r\n"
                    "SOAPAction: \"{}#{}\"\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{}",
                    service_->path, to_string(service_->router), service_->type, action, body.size(), body);
    // The player waits for the last one.
    const auto patience = std::chrono::milliseconds(even_if_stopped ? 1000 : 4000);
    return http_request(
               service_->router, request, [&] { return stop_ && !even_if_stopped; }, patience)
        .value_or("");
}

bool PortMapping::add_upnp_port() {
    // Some routers know only ports that stay open. Those are closed at the end too.
    for (const unsigned lease_s : {kLeaseS, 0U}) {
        for (int i = 0; i < kPortsTried && !stop_; ++i) {
            const auto outside = static_cast<std::uint16_t>(port_ + i);
            const std::string answer =
                order("AddPortMapping",
                      std::format("<NewRemoteHost></NewRemoteHost><NewExternalPort>{}</NewExternalPort>"
                                  "<NewProtocol>UDP</NewProtocol><NewInternalPort>{}</NewInternalPort>"
                                  "<NewInternalClient>{}</NewInternalClient><NewEnabled>1</NewEnabled>"
                                  "<NewPortMappingDescription>Circuit</NewPortMappingDescription>"
                                  "<NewLeaseDuration>{}</NewLeaseDuration>",
                                  outside, port_, ip_text(home_ip_), lease_s));
            if (answer.find("AddPortMappingResponse") == std::string::npos) {
                continue;
            }
            opened_port_ = outside;
            const std::string outcome = order("GetExternalIPAddress", "");
            const auto ip = address_from_text(element(outcome, "NewExternalIPAddress"));
            if (!ip || is_private(ip->ip)) {
                return false; // Another router, or the provider's, is before it.
            }
            found({ip->ip, outside});
            return true;
        }
    }
    return false;
}

bool PortMapping::open_by_upnp() {
    if (service_) {
        return add_upnp_port(); // Again, before the time is up.
    }
    const auto socket = UdpSocket::open(0);
    if (!socket) {
        return false;
    }
    for (const std::string_view wanted : {"urn:schemas-upnp-org:device:InternetGatewayDevice:1",
                                          "urn:schemas-upnp-org:device:InternetGatewayDevice:2"}) {
        const std::string search =
            std::format("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\n"
                        "MX: 2\r\nST: {}\r\n\r\n",
                        wanted);
        const std::vector<std::uint8_t> bytes(search.begin(), search.end());
        socket.value().send(routers_.upnp_search, bytes);
    }
    std::vector<Location> asked;
    const auto end = Clock::now() + std::chrono::seconds(3);
    while (!stop_ && Clock::now() < end) {
        socket.value().wait(std::chrono::milliseconds(50));
        std::array<std::uint8_t, 2048> buffer{};
        const auto received = socket.value().receive(buffer);
        if (!received) {
            continue;
        }
        const std::string answer(buffer.begin(),
                                 buffer.begin() + static_cast<std::ptrdiff_t>(received->size));
        const auto location = location_from_answer(answer, received->from.ip);
        constexpr std::size_t kMostAsked = 8;
        if (!location || asked.size() >= kMostAsked || std::ranges::find(asked, *location) != asked.end()) {
            continue;
        }
        asked.push_back(*location);
        const auto description =
            http_request(location->server, get_request(*location), [this] { return stop_.load(); });
        const auto service = description ? port_service(*description) : std::nullopt;
        if (!service) {
            continue;
        }
        service_ = Service{location->server, service->path, service->type};
        if (add_upnp_port()) {
            core::log_info("The router opened a port for friends, by UPnP");
            return true;
        }
        close_again();
        service_.reset();
    }
    return false;
}

bool PortMapping::open_by_nat_pmp() {
    // RFC 6886, most significant byte first. Both requests begin with version 0.
    const auto socket = UdpSocket::open(0);
    if (!socket) {
        return false;
    }
    const auto high = [](std::uint32_t value) { return static_cast<std::uint8_t>((value >> 8U) & 255U); };
    const auto low = [](std::uint32_t value) { return static_cast<std::uint8_t>(value & 255U); };
    const std::array<std::uint8_t, 2> address_request{0, 0};
    const std::array<std::uint8_t, 12> port_request{
        0, 1, 0, 0, high(port_), low(port_), high(port_), low(port_), 0, 0, high(kLeaseS), low(kLeaseS)};
    std::optional<Address> router;
    std::uint32_t ip = 0;
    std::uint16_t outside = 0;
    // Three times: these get lost too.
    for (int attempt = 0; attempt < 3 && !stop_; ++attempt) {
        for (const Address& each : routers_.nat_pmp) {
            if (!router || *router == each) {
                socket.value().send(each, address_request);
                socket.value().send(each, port_request);
            }
        }
        const auto end = Clock::now() + std::chrono::milliseconds(500);
        while (!stop_ && Clock::now() < end) {
            socket.value().wait(std::chrono::milliseconds(50));
            std::array<std::uint8_t, 64> answer{};
            const auto received = socket.value().receive(answer);
            if (!received || received->size < 12 || answer[0] != 0 || answer[2] != 0 || answer[3] != 0 ||
                std::ranges::find(routers_.nat_pmp, received->from) == routers_.nat_pmp.end() ||
                (router && *router != received->from)) {
                continue;
            }
            router = received->from;
            if (answer[1] == 128) {
                ip = (static_cast<std::uint32_t>(answer[8]) << 24U) |
                     (static_cast<std::uint32_t>(answer[9]) << 16U) |
                     (static_cast<std::uint32_t>(answer[10]) << 8U) | answer[11];
            } else if (answer[1] == 129 && received->size >= 16) {
                outside = static_cast<std::uint16_t>((answer[10] << 8U) | answer[11]);
                pmp_router_ = router;
            }
            if (ip != 0 && outside != 0) {
                if (is_private(ip)) {
                    return false;
                }
                core::log_info("The router opened a port for friends, by NAT-PMP");
                found({ip, outside});
                return true;
            }
        }
    }
    return false;
}

void PortMapping::close_again() {
    if (service_ && opened_port_ != 0) {
        static_cast<void>(
            order("DeletePortMapping",
                  std::format("<NewRemoteHost></NewRemoteHost><NewExternalPort>{}</NewExternalPort>"
                              "<NewProtocol>UDP</NewProtocol>",
                              opened_port_),
                  true));
        opened_port_ = 0;
    }
    if (pmp_router_) {
        if (const auto socket = UdpSocket::open(0)) {
            const std::array<std::uint8_t, 12> request{0,
                                                       1,
                                                       0,
                                                       0,
                                                       static_cast<std::uint8_t>(port_ >> 8U),
                                                       static_cast<std::uint8_t>(port_ & 255U),
                                                       0,
                                                       0,
                                                       0,
                                                       0,
                                                       0,
                                                       0};
            socket.value().send(*pmp_router_, request);
        }
        pmp_router_.reset();
    }
}

} // namespace circuit::net

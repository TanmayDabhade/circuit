#include "engine/net/http.h"

#include "engine/net/system_socket.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstddef>

namespace circuit::net {
namespace {

using namespace system;

constexpr int kStepMs = 100;
constexpr std::size_t kMostBytes = std::size_t{256} * 1024;

std::string lower(std::string_view text) {
    std::string result(text);
    std::ranges::transform(result, result.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return result;
}

std::optional<std::size_t> number(std::string_view text, int base) {
    while (!text.empty() && text.front() == ' ') {
        text.remove_prefix(1);
    }
    std::size_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, base);
    return error == std::errc() && value <= kMostBytes ? std::optional(value) : std::nullopt;
}

/// Each piece after a line with its length; the last has none.
std::optional<std::string> joined_chunks(std::string_view rest) {
    std::string body;
    while (true) {
        const auto line = rest.find("\r\n");
        if (line == std::string_view::npos) {
            return std::nullopt;
        }
        const auto size = number(rest.substr(0, line), 16);
        if (!size || rest.size() < line + 2 + *size) {
            return std::nullopt;
        }
        if (*size == 0) {
            return body;
        }
        body += rest.substr(line + 2, *size);
        rest.remove_prefix(std::min(line + 2 + *size + 2, rest.size()));
    }
}

} // namespace

std::optional<std::string> http_body(std::string_view answer, bool ended) {
    const auto gap = answer.find("\r\n\r\n");
    if (gap == std::string_view::npos || !answer.starts_with("HTTP/1.") || answer.substr(8, 5) != " 200 ") {
        return std::nullopt;
    }
    const std::string head = lower(answer.substr(0, gap + 2));
    const std::string_view body = answer.substr(gap + 4);
    if (head.find("transfer-encoding: chunked") != std::string::npos) {
        return joined_chunks(body);
    }
    constexpr std::string_view kLength = "\r\ncontent-length:";
    if (const auto at = head.find(kLength); at != std::string::npos) {
        const auto size = number(std::string_view(head).substr(at + kLength.size()), 10);
        return size && body.size() >= *size ? std::optional(std::string(body.substr(0, *size)))
                                            : std::nullopt;
    }
    return ended ? std::optional(std::string(body)) : std::nullopt;
}

std::optional<std::string> http_request(const Address& server, std::string_view request,
                                        const std::function<bool()>& stopped,
                                        std::chrono::milliseconds patience) {
    const auto end = std::chrono::steady_clock::now() + patience;
    const auto wait = [&](const Socket& socket, bool to_write) {
        while (!stopped() && std::chrono::steady_clock::now() < end) {
            if (wait_for(socket.get(), to_write, kStepMs)) {
                return true;
            }
        }
        return false;
    };
    if (!system_ready()) {
        return std::nullopt;
    }
    const Socket socket(::socket(AF_INET, SOCK_STREAM, 0));
    if (!socket.good() || !make_unblocking(socket.get())) {
        return std::nullopt;
    }
#ifdef SO_NOSIGPIPE
    const int on = 1;
    static_cast<void>(::setsockopt(socket.get(), SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on)));
#endif
#ifdef MSG_NOSIGNAL
    constexpr int kFlags = MSG_NOSIGNAL; // An error and no signal if the other side has closed.
#else
    constexpr int kFlags = 0;
#endif
    const sockaddr_in address = to_system(server);
    // It goes on in the background; if it fails, sending does too.
    const int connected = ::connect(socket.get(), general(address), sizeof(address));
    static_cast<void>(connected);
    while (!request.empty()) {
        if (!wait(socket, true)) {
            return std::nullopt;
        }
        const auto sent = ::send(socket.get(), request.data(), static_cast<Length>(request.size()), kFlags);
        if (sent <= 0) {
            return std::nullopt;
        }
        request.remove_prefix(static_cast<std::size_t>(sent));
    }
    std::string answer;
    std::array<char, 4096> buffer{};
    while (answer.size() < kMostBytes) {
        if (!wait(socket, false)) {
            return std::nullopt;
        }
        const auto count = ::recv(socket.get(), buffer.data(), static_cast<Length>(buffer.size()), 0);
        answer.append(buffer.data(), count > 0 ? static_cast<std::size_t>(count) : 0);
        if (auto body = http_body(answer, count <= 0)) {
            return body;
        }
        if (count <= 0) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

} // namespace circuit::net

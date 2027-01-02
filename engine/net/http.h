#pragma once

#include "engine/net/address.h"

#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace circuit::net {

/// Sends one HTTP request to a device at home and returns the body of its answer. Nothing for an error, an
/// answer that is not "200", one over 256 kB, or after `patience`. `stopped` ends it early.
std::optional<std::string> http_request(const Address& server, std::string_view request,
                                        const std::function<bool()>& stopped,
                                        std::chrono::milliseconds patience = std::chrono::seconds(4));

/// The body of a whole answer, as above. Nothing if it is not whole yet.
std::optional<std::string> http_body(std::string_view answer, bool ended);

} // namespace circuit::net

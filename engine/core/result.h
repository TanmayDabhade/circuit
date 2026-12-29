#pragma once

#include <string>
#include <utility>
#include <variant>

namespace circuit::core {

/// A failure described for the person who has to act on it.
struct Error {
    std::string message;
};

/// A value or the reason there is none. Stands in for std::expected until the project moves to C++23.
/// Check with `if (!result)` before calling value(); value() on an error throws std::bad_variant_access.
template <typename T> class [[nodiscard]] Result {
public:
    Result(T value) : content_(std::in_place_index<0>, std::move(value)) {}
    Result(Error error) : content_(std::in_place_index<1>, std::move(error)) {}

    explicit operator bool() const { return content_.index() == 0; }
    T& value() & { return std::get<0>(content_); }
    const T& value() const& { return std::get<0>(content_); }
    T&& value() && { return std::get<0>(std::move(content_)); }
    const Error& error() const { return std::get<1>(content_); }

private:
    std::variant<T, Error> content_;
};

/// Success or an error, for operations without a value.
template <> class [[nodiscard]] Result<void> {
public:
    Result() = default;
    Result(Error error) : error_(std::move(error)), ok_(false) {}

    explicit operator bool() const { return ok_; }
    const Error& error() const { return error_; }

private:
    Error error_;
    bool ok_ = true;
};

} // namespace circuit::core

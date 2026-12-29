#include "engine/core/key_value_file.h"

#include "engine/core/file.h"

#include <cmath>
#include <format>
#include <locale>
#include <optional>
#include <sstream>
#include <utility>

namespace circuit::core {
namespace {

std::string_view trimmed(std::string_view text) {
    constexpr std::string_view kSpace = " \t\r";
    const auto first = text.find_first_not_of(kSpace);
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(kSpace) - first + 1);
}

/// Locale-independent, unlike strtod. (std::from_chars for double needs a newer macOS than Circuit targets.)
std::optional<double> parse_number(std::string_view text) {
    std::istringstream stream{std::string(text)};
    stream.imbue(std::locale::classic());
    double value = 0.0;
    stream >> value;
    if (stream.fail() || !stream.eof() || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

} // namespace

Result<KeyValueFile> KeyValueFile::load(const std::filesystem::path& path) {
    auto bytes = read_file(path);
    if (!bytes) {
        return bytes.error();
    }
    const std::string text(bytes.value().begin(), bytes.value().end());
    return parse(text, to_utf8(path.filename()));
}

Result<KeyValueFile> KeyValueFile::parse(std::string_view text, std::string name) {
    KeyValueFile file;
    file.name_ = std::move(name);
    int line_number = 0;
    while (!text.empty()) {
        ++line_number;
        const auto end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        line = trimmed(line.substr(0, line.find('#')));
        if (line.empty()) {
            continue;
        }
        const auto equals = line.find('=');
        const std::string_view key = trimmed(line.substr(0, equals));
        if (equals == std::string_view::npos || key.empty()) {
            return Error{std::format("{}:{}: expected 'key = value'", file.name_, line_number)};
        }
        if (!file.values_.emplace(key, trimmed(line.substr(equals + 1))).second) {
            return Error{std::format("{}:{}: duplicate key '{}'", file.name_, line_number, key)};
        }
    }
    return file;
}

Error KeyValueFile::problem(std::string_view key, std::string_view what) const {
    return Error{std::format("{}: '{}' {}", name_, key, what)};
}

Result<std::string> KeyValueFile::text(std::string_view key) const {
    const auto found = values_.find(key);
    if (found == values_.end()) {
        return problem(key, "is missing");
    }
    return found->second;
}

Result<double> KeyValueFile::number(std::string_view key) const {
    const auto value = text(key);
    if (!value) {
        return value.error();
    }
    if (const auto number = parse_number(value.value())) {
        return *number;
    }
    return problem(key, "is not a finite number");
}

Result<bool> KeyValueFile::boolean(std::string_view key) const {
    const auto value = text(key);
    if (!value) {
        return value.error();
    }
    if (value.value() == "true") {
        return true;
    }
    if (value.value() == "false") {
        return false;
    }
    return problem(key, "must be true or false");
}

Result<std::vector<double>> KeyValueFile::numbers(std::string_view key, std::size_t count) const {
    const auto value = text(key);
    if (!value) {
        return value.error();
    }
    std::vector<double> numbers;
    std::istringstream words(value.value());
    for (std::string word; words >> word;) {
        const auto number = parse_number(word);
        if (!number) {
            return problem(key, "contains something that is not a finite number");
        }
        numbers.push_back(*number);
    }
    if (numbers.size() != count) {
        return problem(key, std::format("needs {} numbers, has {}", count, numbers.size()));
    }
    return numbers;
}

} // namespace circuit::core

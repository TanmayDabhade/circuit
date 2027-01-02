#pragma once

#include "engine/core/result.h"

#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace circuit::core {

/// Reader for Circuit's data files: one `key = value` per line, `#` starts a comment.
///
/// Typed getters report the file, key and problem instead of substituting a default, so a typo in an
/// aircraft definition is an error and not a silently different aircraft.
class KeyValueFile {
public:
    static Result<KeyValueFile> load(const std::filesystem::path& path);
    /// `name` appears in error messages.
    static Result<KeyValueFile> parse(std::string_view text, std::string name);

    bool contains(std::string_view key) const { return values_.contains(key); }
    Result<std::string> text(std::string_view key) const;
    Result<double> number(std::string_view key) const;
    Result<bool> boolean(std::string_view key) const;
    /// Whitespace-separated numbers; exactly `count` of them.
    Result<std::vector<double>> numbers(std::string_view key, std::size_t count) const;

    const std::map<std::string, std::string, std::less<>>& values() const { return values_; }

    /// An error that names the file and the key.
    Error problem(std::string_view key, std::string_view what) const;

private:
    std::string name_;
    std::map<std::string, std::string, std::less<>> values_;
};

} // namespace circuit::core

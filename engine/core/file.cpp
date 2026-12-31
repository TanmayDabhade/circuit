#include "engine/core/file.h"

#include <format>
#include <fstream>
#include <system_error>

namespace circuit::core {

Result<std::vector<std::uint8_t>> read_file(const std::filesystem::path& path) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error) {
        return Error{std::format("Cannot read {}: {}", to_utf8(path), error.message())};
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    std::ifstream stream(path, std::ios::binary);
    stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!stream) {
        return Error{std::format("Cannot read {}: the file could not be read completely", to_utf8(path))};
    }
    return bytes;
}

Result<void> replace_file(const std::filesystem::path& path, std::string_view text) {
    std::filesystem::path unfinished = path;
    unfinished += ".new";
    const auto failed = [&](const std::string& reason) {
        std::error_code ignored;
        std::filesystem::remove(unfinished, ignored);
        return Error{std::format("Could not save {}: {}", to_utf8(path), reason)};
    };
    std::ofstream file(unfinished, std::ios::trunc);
    file << text;
    file.close();
    if (file.fail()) {
        return failed("writing failed");
    }
    std::error_code error;
    std::filesystem::rename(unfinished, path, error); // Replaces what is there, on Windows too.
    if (error) {
        return failed(error.message());
    }
    return {};
}

std::string to_utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

std::filesystem::path path_from_utf8(std::string_view text) {
    return {std::u8string(text.begin(), text.end())};
}

} // namespace circuit::core

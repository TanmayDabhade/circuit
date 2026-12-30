#include "engine/core/resource_store.h"

#include "engine/core/file.h"
#include "engine/core/sha256.h"

#include <format>
#include <sstream>
#include <string>

namespace circuit::core {

Result<ResourceStore> ResourceStore::open(std::filesystem::path root) {
    const auto manifest = read_file(root / "manifest.txt");
    if (!manifest) {
        return Error{std::format("Circuit's data files are missing. {}", manifest.error().message)};
    }

    std::string problems;
    std::size_t file_count = 0;
    std::istringstream lines(std::string(manifest.value().begin(), manifest.value().end()));
    for (std::string line; std::getline(lines, line);) {
        if (line.ends_with('\r')) {
            line.pop_back(); // Tools on Windows may write CRLF.
        }
        std::istringstream fields(line);
        std::string expected_hash;
        std::uintmax_t expected_size = 0;
        std::string relative;
        if (!(fields >> expected_hash >> expected_size >> std::ws) || !std::getline(fields, relative)) {
            return Error{std::format("The resource manifest is damaged near '{}'", line)};
        }
        ++file_count;
        const auto bytes = read_file(root / relative);
        if (!bytes) {
            problems += std::format("\n  missing: {}", relative);
        } else if (bytes.value().size() != expected_size || sha256_hex(bytes.value()) != expected_hash) {
            problems += std::format("\n  damaged: {}", relative);
        }
    }
    if (file_count == 0) {
        return Error{"The resource manifest is empty"};
    }
    if (!problems.empty()) {
        return Error{std::format("Some of Circuit's data files are missing or damaged:{}", problems)};
    }
    return ResourceStore(std::move(root), file_count);
}

} // namespace circuit::core

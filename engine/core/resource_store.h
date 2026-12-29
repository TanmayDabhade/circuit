#pragma once

#include "engine/core/result.h"

#include <filesystem>
#include <string_view>
#include <utility>
#include <vector>

namespace circuit::core {

/// The application's read-only files, addressed by paths relative to the resource root,
/// for example "assets/aircraft/f16c/f16c_lod0.glb".
///
/// The build writes `manifest.txt` beside the files with the SHA-256, size and path of each one.
/// open() checks every entry, so a damaged installation is reported before a window appears.
class ResourceStore {
public:
    static Result<ResourceStore> open(std::filesystem::path root);

    std::filesystem::path path(std::string_view relative) const { return root_ / relative; }
    const std::filesystem::path& root() const { return root_; }
    std::size_t file_count() const { return file_count_; }

private:
    ResourceStore(std::filesystem::path root, std::size_t file_count)
        : root_(std::move(root)), file_count_(file_count) {}

    std::filesystem::path root_;
    std::size_t file_count_;
};

} // namespace circuit::core

#include "game/detail_level.h"

#include <array>
#include <string>
#include <string_view>

namespace circuit::game {
namespace {

/// Below this size the next coarser level takes over. In pictures of the F-16C from three sides the switch
/// then changes less than moving it by half a pixel does. tools/make_f16c_level.py reduces the pictures of
/// the levels to 1024 and 512 pixels, which must stay well above these sizes.
constexpr std::array<double, 2> kCoarserBelowPx{400.0, 150.0};
/// The finer level returns when the model is this much larger than that.
constexpr double kMargin = 1.2;

} // namespace

std::vector<std::filesystem::path> detail_files(const std::filesystem::path& model) {
    constexpr std::string_view kMostDetailed = "_lod0";
    const std::string stem = model.stem().string();
    std::vector<std::filesystem::path> files{model};
    if (stem.ends_with(kMostDetailed)) {
        const std::string name = stem.substr(0, stem.size() - kMostDetailed.size());
        for (const char* suffix : {"_lod1", "_lod2"}) {
            files.push_back(model.parent_path() / (name + suffix + model.extension().string()));
        }
    }
    return files;
}

std::size_t DetailLevel::update(double size_px) {
    while (level_ + 1 < levels_ && level_ < kCoarserBelowPx.size() && size_px < kCoarserBelowPx[level_]) {
        ++level_;
    }
    while (level_ > 0 && size_px > kCoarserBelowPx[level_ - 1] * kMargin) {
        --level_;
    }
    return level_;
}

} // namespace circuit::game

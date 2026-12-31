#pragma once

#include <cstddef>
#include <filesystem>
#include <vector>

namespace circuit::game {

/// The files of a model from the most detailed to the coarsest. A name that ends in _lod0 stands for three:
/// _lod1 and _lod2 lie beside it. Any other is alone.
std::vector<std::filesystem::path> detail_files(const std::filesystem::path& model);

/// Chooses how detailed a model to draw by its size on the screen. Between two limits it stays with the level
/// it has, so a model whose size wavers does not switch to and fro.
class DetailLevel {
public:
    /// `levels` is how many there are, up to three.
    explicit DetailLevel(std::size_t levels) : levels_(levels) {}

    /// 0 is the most detailed. `size_px` is the length of the model in pixels, seen from the side.
    std::size_t update(double size_px);

private:
    std::size_t levels_;
    std::size_t level_ = 0;
};

} // namespace circuit::game

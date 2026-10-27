#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace ayt::ay2d::editor {

struct SpriteClipPackageReport2D {
    std::vector<std::string> outputPaths;
    std::size_t decodedRgbaBytes = 0;
};

/// Inspect a raw .spc document and fully decode every referenced PNG. All
/// paths must be ordinary files below sourceRoot; errors leave out unchanged.
/// Used by ProjectBuild before selected loose/Pak publication.
[[nodiscard]] bool inspectSpriteClipPackage2D(
    const std::filesystem::path& sourceRoot,
    const std::filesystem::path& documentRelative,
    SpriteClipPackageReport2D& out,
    std::string& error);

} // namespace ayt::ay2d::editor

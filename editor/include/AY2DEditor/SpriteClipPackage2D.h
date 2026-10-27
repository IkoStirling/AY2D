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

/// Inspect a version-2 .sproutes and its explicit .spc/PNG closure. Every
/// route is validated against that clip set; output paths are sorted.
[[nodiscard]] bool inspectSpriteClipRoutePackage2D(
    const std::filesystem::path& sourceRoot,
    const std::filesystem::path& routeRelative,
    SpriteClipPackageReport2D& out,
    std::string& error);

} // namespace ayt::ay2d::editor

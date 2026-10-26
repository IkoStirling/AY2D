#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace ayt::ay2d::editor {

struct ParametricSpritePackageReport2D {
    std::size_t textureCount = 0;
    std::size_t totalBytes = 0;
    std::size_t decodedRgbaBytes = 0;
    std::vector<std::string> outputPaths;
};

/// Validate one author JSON and fully decode every referenced base/variant
/// loose texture within per-image and aggregate RGBA8 budgets, then
/// publish a relocatable directory with canonical JSON and the same relative
/// texture paths. Output must not exist. Failure preserves output and report.
/// Source and destination must remain quiescent; this is not a Pak writer.
[[nodiscard]] bool packageParametricSprite2D(
    const std::filesystem::path& sourceRoot,
    const std::filesystem::path& documentRelative,
    const std::filesystem::path& outputRoot,
    ParametricSpritePackageReport2D& report, std::string& error);

} // namespace ayt::ay2d::editor

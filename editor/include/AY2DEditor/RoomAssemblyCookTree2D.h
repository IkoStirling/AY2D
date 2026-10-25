#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace ayt::ay2d::editor {

struct RoomAssemblyCookTreeReport2D {
    std::size_t recipeCount = 0;
    std::size_t cookedBytes = 0;
    std::vector<std::string> cookedPaths;
};

/// Cook every canonical .ayrooms.json under one source tree into a fresh .rmb
/// tree. All recipes are parsed, seed-audited and encoded before any output is
/// published. Source and destination trees must remain quiescent during cook.
/// The output directory and output report are unchanged on failure.
/// At most 512 recipes and 64 MiB combined source/cooked bytes are accepted.
[[nodiscard]] bool cookRoomAssemblyTree2D(
    const std::filesystem::path& sourceRoot,
    const std::filesystem::path& outputRoot,
    RoomAssemblyCookTreeReport2D& report, std::string& error);

} // namespace ayt::ay2d::editor

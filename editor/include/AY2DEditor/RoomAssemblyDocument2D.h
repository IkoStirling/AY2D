#pragma once

#include <AY2D/RoomAssembly2D.h>

#include <string>

namespace ayt::ay2d::editor {

/// Schema-1 UTF-8 JSON for authored room assembly content. Tile rows use
/// '#' for wall and '.' for floor; seed is a decimal string to preserve all
/// 64 bits through JSON editors. This is an authoring interchange, not a
/// save-game record. Invalid input leaves the caller's config unchanged.
[[nodiscard]] bool loadRoomAssemblyDocument2D(
    const std::string& json, RoomAssemblyConfig2D& config, std::string& error);

/// Validate then encode the complete recipe. Invalid config leaves json
/// unchanged; the game still chooses when and where to publish the content.
[[nodiscard]] bool saveRoomAssemblyDocument2D(
    const RoomAssemblyConfig2D& config, std::string& json, std::string& error);

} // namespace ayt::ay2d::editor

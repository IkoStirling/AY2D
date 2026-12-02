#pragma once

#include <AY2D/RoomAssembly2D.h>

#include <string>

namespace ayt::ay2d::editor {

/// Schema-1 UTF-8 JSON for authored room assembly content. Tile rows use
/// '#' for wall and '.' for floor; seed is a decimal string to preserve all
/// 64 bits through JSON editors. This is an authoring interchange, not a
/// save-game record. Duplicate keys anywhere in the recipe are invalid.
/// Invalid input leaves the caller's config unchanged.
[[nodiscard]] bool loadRoomAssemblyDocument2D(
    const std::string& json, RoomAssemblyConfig2D& config, std::string& error);

/// Validate then encode the complete recipe. Invalid config leaves json
/// unchanged; the game still chooses when and where to publish the content.
[[nodiscard]] bool saveRoomAssemblyDocument2D(
    const RoomAssemblyConfig2D& config, std::string& json, std::string& error);

/// Version-1 JSON for consumed room anchors, bound to a rebuilt generation.
/// Object-specific records remain in the game-owned world save. Load rejects
/// changed generation, unknown or duplicate IDs and leaves state unchanged.
[[nodiscard]] bool loadRoomMarkerStateDocument2D(
    const RoomLevel2D& level, const std::string& json,
    RoomMarkerState2D& state, std::string& error);

/// Validate against the current generated level before writing a save record.
/// Failure leaves json unchanged.
[[nodiscard]] bool saveRoomMarkerStateDocument2D(
    const RoomLevel2D& level, const RoomMarkerState2D& state,
    std::string& json, std::string& error);

} // namespace ayt::ay2d::editor

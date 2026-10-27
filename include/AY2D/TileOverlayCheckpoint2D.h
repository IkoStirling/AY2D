#pragma once

#include "AY2D/TileEditJournal2D.h"

#include <cstdint>
#include <span>
#include <vector>

namespace ayt::ay2d {

enum class TileOverlayCheckpointStatus2D : std::uint8_t {
    Ok, InvalidState, InvalidBytes, UnsupportedVersion, BaseMismatch,
    Capacity, TileConflict
};

/// Encode at most 4096 changed cells relative to an immutable authored map.
/// Both maps must have identical geometry, packing and collision metadata.
/// The version-1 AYTO record uses row-major cells and an FNV checksum for
/// accidental corruption detection, not authenticity. Failure preserves out.
[[nodiscard]] TileOverlayCheckpointStatus2D encodeTileOverlayCheckpoint2D(
    const Tilemap& authored, const Tilemap& current,
    std::vector<std::uint8_t>& out) noexcept;

/// Restore into a journal exclusively owning a *fresh* copy of authored.
/// Validation and one atomic edit batch precede a generation reset, requiring
/// render/collision/navigation consumers with old tokens to fully refresh.
/// Failure preserves the map and journal. The Host owns atomic file replacement
/// and any same-slot commit with matter or other game state.
[[nodiscard]] TileOverlayCheckpointStatus2D restoreTileOverlayCheckpoint2D(
    std::span<const std::uint8_t> bytes, const Tilemap& authored,
    TileEditJournal2D& journal) noexcept;

} // namespace ayt::ay2d

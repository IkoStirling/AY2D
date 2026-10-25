#pragma once

#include "AY2D/MatterGrid2D.h"
#include "AY2D/TileEditJournal2D.h"

#include <span>
#include <vector>

namespace ayt::ay2d {

/// One terrain edit and its explicit expected/new matter cell. The game maps
/// tile IDs to matter solidity and handles displaced mass before submission.
struct TileMatterEdit2D {
    TileEdit2D tile;
    MatterCell2D expectedMatter;
    MatterCell2D replacementMatter;
};

struct TileMatterResult2D {
    TileEditStatus2D tileStatus = TileEditStatus2D::Ok;
    MatterError2D matterStatus = MatterError2D::None;
    bool committed = false;
    TileEditToken2D token;
    std::vector<ChunkCoord> matterChunks; // Unique changed 32x32 chunks.
};

/// Stage a full candidate matter grid, then atomically apply one optimistic
/// Tilemap batch and publish the staged matter state without allocation.
/// Only a single owner may observe/mutate either state during this call.
/// Tilemap IDs and matter solidity are caller-authored, not inferred.
[[nodiscard]] TileMatterResult2D applyTileMatterEdits(
    TileEditJournal2D& journal, MatterGrid2D& matter,
    TileEditToken2D expected, std::span<const TileMatterEdit2D> edits) noexcept;

} // namespace ayt::ay2d

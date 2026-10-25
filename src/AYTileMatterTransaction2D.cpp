#include "AY2D/TileMatterTransaction2D.h"

#include <algorithm>
#include <new>

namespace ayt::ay2d {
namespace {
bool lessChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.y == b.y ? a.x < b.x : a.y < b.y;
}
bool sameChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.x == b.x && a.y == b.y;
}
} // namespace

TileMatterResult2D applyTileMatterEdits(TileEditJournal2D& journal,
    MatterGrid2D& matter, TileEditToken2D expected,
    std::span<const TileMatterEdit2D> edits) noexcept {
    TileMatterResult2D result;
    result.token = journal.token();
    if (journal.cols() != matter.cols() || journal.rows() != matter.rows()
        || !matter.cols() || !matter.rows()) {
        result.tileStatus = TileEditStatus2D::Invalid;
        result.matterStatus = MatterError2D::Invalid;
        return result;
    }
    if (edits.size() > TileEditJournal2D::kMaxEdits) {
        result.tileStatus = TileEditStatus2D::Capacity;
        return result;
    }
    try {
        std::vector<TileEdit2D> tiles;
        tiles.reserve(edits.size());
        result.matterChunks.reserve(edits.size());
        MatterGrid2D candidate;
        if (!edits.empty()) candidate = matter;
        for (const auto& edit : edits) {
            const auto* current = matter.cell(edit.tile.cell);
            if (!current || (edit.tile.expected == edit.tile.replacement
                    && edit.expectedMatter != edit.replacementMatter)) {
                result.matterStatus = MatterError2D::Invalid;
                result.matterChunks.clear();
                return result;
            }
            if (*current != edit.expectedMatter) {
                result.tileStatus = TileEditStatus2D::Conflict;
                result.matterChunks.clear();
                return result;
            }
            result.matterStatus = candidate.setCell(edit.tile.cell,
                edit.replacementMatter);
            if (result.matterStatus != MatterError2D::None) {
                result.matterChunks.clear();
                return result;
            }
            tiles.push_back(edit.tile);
            if (edit.expectedMatter != edit.replacementMatter)
                result.matterChunks.push_back({
                    edit.tile.cell.x / static_cast<std::int32_t>(MatterGrid2D::kDirtyChunkWidth),
                    edit.tile.cell.y / static_cast<std::int32_t>(MatterGrid2D::kDirtyChunkWidth)});
        }
        std::sort(result.matterChunks.begin(), result.matterChunks.end(), lessChunk);
        result.matterChunks.erase(std::unique(result.matterChunks.begin(),
            result.matterChunks.end(), sameChunk), result.matterChunks.end());
        result.tileStatus = journal.apply(expected, tiles);
        result.token = journal.token();
        if (result.tileStatus != TileEditStatus2D::Ok) {
            result.matterChunks.clear();
            return result;
        }
        if (!edits.empty()) matter.swapState(candidate);
        result.committed = true;
        return result;
    } catch (const std::bad_alloc&) {
        result.tileStatus = TileEditStatus2D::Capacity;
        result.matterStatus = MatterError2D::Capacity;
        result.matterChunks.clear();
        return result;
    }
}

} // namespace ayt::ay2d

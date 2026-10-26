#include "AY2D/TileMixtureTransaction2D.h"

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
TileMixtureStatus2D mapTileStatus(TileEditStatus2D status) noexcept {
    switch (status) {
    case TileEditStatus2D::Ok: return TileMixtureStatus2D::Ok;
    case TileEditStatus2D::Conflict: return TileMixtureStatus2D::StaleTile;
    case TileEditStatus2D::ExternalMutation: return TileMixtureStatus2D::ExternalMutation;
    case TileEditStatus2D::Capacity: return TileMixtureStatus2D::Capacity;
    default: return TileMixtureStatus2D::Invalid;
    }
}
} // namespace

TileMixtureToken2D captureTileMixtureToken2D(
    const TileEditJournal2D& journal, const MatterMixture2D& matter) noexcept {
    return {journal.token(), matter.tick(), matter.checksum()};
}

TileMixtureResult2D applyTileMixtureEdits2D(
    TileEditJournal2D& journal, MatterMixture2D& matter,
    TileMixtureToken2D expected, std::span<const TileMixtureEdit2D> edits,
    TileMixtureExchange2D exchange) noexcept {
    TileMixtureResult2D result;
    result.token = captureTileMixtureToken2D(journal, matter);
    if (journal.cols() != matter.cols() || journal.rows() != matter.rows()
        || !matter.cols() || !matter.rows()
        || (exchange != TileMixtureExchange2D::Conserve
            && exchange != TileMixtureExchange2D::ExplicitSourceSink))
        return result;
    if (expected.tile != result.token.tile) {
        result.status = TileMixtureStatus2D::StaleTile;
        return result;
    }
    if (expected.matterTick != result.token.matterTick
        || expected.matterChecksum != result.token.matterChecksum) {
        result.status = TileMixtureStatus2D::StaleMatter;
        return result;
    }
    if (edits.size() > TileEditJournal2D::kMaxEdits) {
        result.status = TileMixtureStatus2D::Capacity;
        return result;
    }
    try {
        std::vector<TileEdit2D> tiles;
        std::vector<ChunkCoord> changedChunks;
        tiles.reserve(edits.size());
        changedChunks.reserve(edits.size());
        MatterMixture2D candidate;
        if (!edits.empty()) candidate = matter;
        std::array<std::int64_t, kMaximumMatterSpecies2D> gasDelta{}, liquidDelta{};
        std::int64_t heatDelta = 0;
        bool tileChanged = false, matterChanged = false;
        for (const auto& edit : edits) {
            const auto* old = matter.cell(edit.tile.cell);
            if (!old) return result;
            if (*old != edit.expectedMatter) {
                result.status = TileMixtureStatus2D::StaleMatter;
                return result;
            }
            if (candidate.setCell(edit.tile.cell, edit.replacementMatter)
                != MatterError2D::None) return result;
            tiles.push_back(edit.tile);
            tileChanged |= edit.tile.expected != edit.tile.replacement;
            if (*old == edit.replacementMatter) continue;
            matterChanged = true;
            changedChunks.push_back({
                edit.tile.cell.x / static_cast<std::int32_t>(MatterGrid2D::kDirtyChunkWidth),
                edit.tile.cell.y / static_cast<std::int32_t>(MatterGrid2D::kDirtyChunkWidth)});
            heatDelta += edit.replacementMatter.heat - old->heat;
            for (std::uint32_t s = 0; s < matter.speciesCount(); ++s) {
                gasDelta[s] += std::int64_t(edit.replacementMatter.gas[s]) - old->gas[s];
                liquidDelta[s] += std::int64_t(edit.replacementMatter.liquid[s]) - old->liquid[s];
            }
        }
        if (matterChanged && !tileChanged) return result;
        if (exchange == TileMixtureExchange2D::Conserve
            && (heatDelta != 0
                || std::any_of(gasDelta.begin(), gasDelta.end(),
                    [](auto value) { return value != 0; })
                || std::any_of(liquidDelta.begin(), liquidDelta.end(),
                    [](auto value) { return value != 0; }))) {
            result.status = TileMixtureStatus2D::Conservation;
            return result;
        }
        std::sort(changedChunks.begin(), changedChunks.end(), lessChunk);
        changedChunks.erase(std::unique(changedChunks.begin(),
            changedChunks.end(), sameChunk), changedChunks.end());
        result.status = mapTileStatus(journal.apply(expected.tile, tiles));
        result.token.tile = journal.token();
        if (result.status != TileMixtureStatus2D::Ok) return result;
        if (!edits.empty()) matter.swapState(candidate);
        result.token.matterTick = matter.tick();
        result.token.matterChecksum = matter.checksum();
        result.matterChunks.swap(changedChunks);
        result.gasDelta = gasDelta;
        result.liquidDelta = liquidDelta;
        result.heatDelta = heatDelta;
        result.committed = true;
        return result;
    } catch (const std::bad_alloc&) {
        result.status = TileMixtureStatus2D::Capacity;
        return result;
    }
}

} // namespace ayt::ay2d

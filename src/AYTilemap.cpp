// AYTilemap.cpp — Phase 2 chunk-source loader bridge.
//
// design.md §6.2 + §6.3 + §11 Phase 2 / F-18.
//
// All other Tilemap methods are inline in the header (sibling
// `MeshComponent` pattern: short member functions stay inline).
// loadChunkFromSource is the only "real" .cpp file because it
// integrates the chunk-source interface and may grow into a real
// async pump (Phase 3+) without forcing header churn.
//
// Out of scope (Phase 5+ or cross-module PR):
//   - .aytilemap loader / .aytilemap binary format (cross-module
//     PR to AYResource/interface/AYResource/assetsDefs/ITilemap.h).
//   - Per-tile flagsAt backing store (Phase 5+ replaces the
//     `Empty` default with a real .aytilemap-backed data source).
//   - Asynchronous completion via EventBus (Phase 3+).

#include "AY2D/Tilemap.h"

#include "AY2D/ChunkData.h"
#include "AY2D/ChunkRequestHandle.h"
#include "AY2D/TileCoord.h"
#include "AY2D/TileLoadState.h"
#include "AY2D/TilemapChunkSource.h"

#include <algorithm>
#include <type_traits>

namespace ayt::ay2d {

bool loadChunkFromSource(Tilemap&             t,
                        ITilemapChunkSource* source,
                        ChunkCoord           coord) noexcept {
    if (source == nullptr) {
        t.loadState = TileLoadState::Failed;
        return false;
    }
    constexpr uint64_t kChunkSide = 16u;
    const uint64_t startX = coord.x < 0 ? 0u
        : static_cast<uint64_t>(coord.x) * kChunkSide;
    const uint64_t startY = coord.y < 0 ? 0u
        : static_cast<uint64_t>(coord.y) * kChunkSide;
    if (coord.x < 0 || coord.y < 0 || t.cols == 0u || t.rows == 0u
        || startX >= t.cols || startY >= t.rows) {
        t.loadState = TileLoadState::Failed;
        return false;
    }
    t.loadState = TileLoadState::Loading;

    const ChunkRequestHandle handle = source->requestChunk(coord);
    if (!handle.isValid()) {
        // Source refused immediately (queue full / budget). Leave the
        // previous tile array intact; mark loadState Failed so the
        // ECS inspector can surface it (design.md F-18).
        t.loadState = TileLoadState::Failed;
        return false;
    }

    ChunkData chunk;
    if (!source->tryGetChunk(coord, chunk)) {
        // Phase 2 does not yet pump an event loop — synchronous load.
        // The handle was issued; on a real async source we'd register
        // a completion callback. For now, mark Loading and let the
        // caller retry. Phase 3+ swaps to actual async + EventBus.
        //
        // H-3 (audit 2026-09-14): cancel the in-flight handle so
        // future async backends don't leak a pending entry. Today's
        // InMemoryTilemapChunkSource is fully synchronous and
        // requestChunk only returns an invalid handle on rate-gate
        // rejection (already handled above); tryGetChunk on a
        // resident chunk always succeeds. So this branch is
        // currently unreachable, but the cancelChunk call keeps
        // the pending map clean when an async backend ships.
        source->cancelChunk(handle);
        t.loadState = TileLoadState::Loading;
        return false;
    }

    // The source owns a whole 16x16 chunk even at a finite map edge. Validate
    // before allocating a replacement grid so malformed data cannot partially
    // overwrite an earlier delivery.
    constexpr size_t kChunkCells = kChunkSide * kChunkSide;
    const bool validPayload = chunk.mode == TileIdPackMode::Narrow16
        ? chunk.tileIds16.size() == kChunkCells && chunk.tileIds32.empty()
        : chunk.mode == TileIdPackMode::Wide32
            && chunk.tileIds32.size() == kChunkCells && chunk.tileIds16.empty();
    if (chunk.mode != t.mode || !validPayload
        || chunk.coord.x != coord.x || chunk.coord.y != coord.y) {
        source->cancelChunk(handle);
        t.loadState = TileLoadState::Failed;
        return false;
    }
    const size_t expected = static_cast<size_t>(t.cols)
        * static_cast<size_t>(t.rows);
    const size_t copyWidth = static_cast<size_t>(std::min<uint64_t>(
        kChunkSide, t.cols - startX));
    const size_t copyHeight = static_cast<size_t>(std::min<uint64_t>(
        kChunkSide, t.rows - startY));
    const auto apply = [&](auto& current, const auto& incoming,
                           auto fill) {
        if (!current.empty() && current.size() != expected) return false;
        if (expected > current.max_size()) return false;
        const auto patch = [&](auto& storage) {
            for (size_t row = 0u; row < copyHeight; ++row) {
                const size_t destination =
                    (static_cast<size_t>(startY) + row) * t.cols
                    + static_cast<size_t>(startX);
                std::copy_n(incoming.data() + row * kChunkSide,
                    copyWidth, storage.data() + destination);
            }
        };
        if (current.empty()) {
            using Storage = std::decay_t<decltype(current)>;
            Storage next;
            try {
                next.assign(expected, fill);
            } catch (...) {
                return false;
            }
            patch(next);
            current.swap(next);
        } else {
            patch(current);
        }
        return true;
    };
    const bool applied = t.mode == TileIdPackMode::Narrow16
        ? apply(t.tileIds16, chunk.tileIds16,
                t.defaultTileId > 0xffffu ? uint16_t{0}
                    : static_cast<uint16_t>(t.defaultTileId))
        : apply(t.tileIds32, chunk.tileIds32, t.defaultTileId);
    if (!applied) {
        source->cancelChunk(handle);
        t.loadState = TileLoadState::Failed;
        return false;
    }
    t.loadState = TileLoadState::Loaded;
    // Phase 3C (design.md §14.2): successful delivery bumps the
    // resident count to the finite grid size and counts as one
    // mutation. Failure paths (null source / width mismatch /
    // handle invalid / tryGetChunk returns false) leave both
    // counters untouched — verified by Test_CountersWired.
    const size_t residentCount = (t.mode == TileIdPackMode::Narrow16)
        ? t.tileIds16.size()
        : t.tileIds32.size();
    t.counters.tiles_resident.store(residentCount, std::memory_order_relaxed);
    t.counters.tiles_mutated.fetch_add(1u, std::memory_order_relaxed);
    return true;
}

// P3D.2 (§13.17): world-space AABB of one cell, centered on
// `cellToWorld(c)` (R-3E.5 cell-center) with extent = half the
// tile dimensions. Pure 4-line composition; kept out-of-line so
// future SIMD / bulk variants can grow here without header
// churn. The naive corner-port `min = cellToWorld(c); max =
// cellToWorld(c+{1,1})` would be off by half a cell because
// `cellToWorld` returns the cell center, not the corner.
//
// `cellOrigin` defaults to world `(0, 0)` to match the P3E
// world-coord `setTile` / `getTile` overloads; a future cross-
// module PR (camera composition, §4.2.1) lifts this to a
// member-field-driven origin.
ayt::math::FRectangle Tilemap::aabbOfCell(TileCoord c) const noexcept {
    using ayt::math::FVector2;
    // `fromCenterExtent(center, extent)` is named `extent` but
    // multiplies by 0.5 internally (see MathTypes.cpp:2039-2042),
    // so we pass the FULL tile dimensions. Passing half-extent
    // would shrink the AABB by 4x.
    const FVector2 center = cellToWorld(
        c,
        cellOrigin,
        static_cast<float>(tileWidth),
        static_cast<float>(tileHeight));
    const FVector2 extent{
        static_cast<float>(tileWidth),
        static_cast<float>(tileHeight),
    };
    return ayt::math::FRectangle::fromCenterExtent(center, extent);
}

} // namespace ayt::ay2d

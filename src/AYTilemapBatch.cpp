// AYTilemapBatch.cpp — Phase 3D batch tile-fill implementations.
//
// design.md §15.4 (counter contract) + §15.2 (semantics):
//   * One batch operation = one mutation event (`tiles_mutated += 1`)
//   * First-write lazy-fill bumps `tiles_resident` to the full
//     `cols * rows` slot count (one bump, not per-cell).
//   * Empty / fully-out-of-range / mode-mismatch / no-size inputs
//     are no-ops — no counter delta, no writes.
//   * Width-mode invariants are preserved (mirrors `loadChunkFromSource`
//     F-18 / §11.3 contract on failure paths).
//
// The helpers below share storage layout with `Tilemap::setTile` so
// the existing per-cell code path continues to behave identically.

#include "AY2D/Tilemap.h"

#include <cstdint>

#include "AYMath/MathTypes.h"

#include "AY2D/TileCoord.h"
#include "AY2D/TileMath.h"
#include "AY2D/TileRect.h"

namespace ayt::ay2d {

namespace {

// Lazily size the storage to `expected` cells, mirroring `setTile`'s
// first-write path (design.md §14.2 + R-3D.4). Returns false on
// allocation failure before any tile write; `grewStorage` reports
// whether a successful call materialized the grid.
bool ensureFirstWriteLazyFill(Tilemap& t,
                             size_t   expected,
                             uint32_t fillNarrow16,
                             uint32_t fillWide32,
                             bool&    grewStorage) noexcept {
    grewStorage = false;
    if (t.mode == TileIdPackMode::Narrow16) {
        if (t.tileIds16.size() != expected) {
            const uint16_t fill = (fillNarrow16 > 0xFFFFu)
                ? uint16_t{0}
                : static_cast<uint16_t>(fillNarrow16);
            try {
                t.tileIds16.assign(expected, fill);
            } catch (...) {
                return false;
            }
            grewStorage = true;
        }
    } else {
        if (t.tileIds32.size() != expected) {
            try {
                t.tileIds32.assign(expected, fillWide32);
            } catch (...) {
                return false;
            }
            grewStorage = true;
        }
    }
    return true;
}

// Bump the per-tilemap counters after a successful batch write.
// Phase 3D invariant: `tiles_mutated += 1` (always), `tiles_resident`
// set to `expected` only when `ensureFirstWriteLazyFill` returned
// true (R-3D.4 — one resident bump per batch that grew storage).
void bumpAfterBatchWrite(Tilemap& t,
                         size_t   expected,
                         bool     grewStorage) noexcept {
    if (grewStorage) {
        t.counters.tiles_resident.store(expected, std::memory_order_relaxed);
    }
    t.counters.tiles_mutated.fetch_add(1u, std::memory_order_relaxed);
}

} // namespace

TileRect gridRect(const Tilemap& t) noexcept {
    if (t.cols == 0 || t.rows == 0) {
        // isEmpty by construction (x1 = y1 = 0).
        return TileRect{};
    }
    return TileRect{
        0, 0,
        static_cast<int32_t>(t.cols),
        static_cast<int32_t>(t.rows),
    };
}

bool setTileRange(Tilemap& t, TileRect r, uint32_t tileId) noexcept {
    if (t.cols == 0 || t.rows == 0)   return false;
    if (isEmpty(r))                   return false;
    // Clamp rect into the grid. After clamping, isEmpty means
    // "fully outside" → no-op.
    r = clampToGrid(r, t.cols, t.rows);
    if (isEmpty(r))                   return false;
    // Validate before lazy allocation/counter mutation. A Narrow16
    // batch that cannot represent the id is a true no-op, matching
    // Tilemap::setTile (AH-3 / §13.37).
    if (t.mode == TileIdPackMode::Narrow16 && tileId > 0xFFFFu) {
        return false;
    }

    const int32_t x0 = r.x0;
    const int32_t y0 = r.y0;
    const int32_t x1 = r.x1;
    const int32_t y1 = r.y1;
    const size_t  expected = static_cast<size_t>(t.cols) * t.rows;

    // First-write lazy-fill MUST use `defaultTileId`, not the batch's
    // tileId. Cells outside the rect should still read as the default
    // — that's the `UntouchedCellReadsDefaultTileId` invariant from
    // Phase 2 §6.3 / DefaultTileIdAppliedOnRead. If we pre-flooded
    // with `tileId`, every lazy-fill would leak the batch value to
    // every cell, breaking the design.md §15.2 contract.
    //
    // For Narrow16, an out-of-range defaultTileId (>0xFFFF) is
    // silently down-converted to 0 (matching `setTile` behavior).
    const uint32_t fill = t.mode == TileIdPackMode::Narrow16
        ? (t.defaultTileId > 0xFFFFu ? uint32_t{0} : t.defaultTileId)
        : t.defaultTileId;

    bool grewStorage = false;
    if (!ensureFirstWriteLazyFill(t, expected, fill, fill, grewStorage))
        return false;

    if (t.mode == TileIdPackMode::Narrow16) {
        const uint16_t id16 = static_cast<uint16_t>(tileId);
        for (int32_t row = y0; row < y1; ++row) {
            const size_t base = static_cast<size_t>(row) * t.cols;
            for (int32_t col = x0; col < x1; ++col) {
                t.tileIds16[base + col] = id16;
            }
        }
    } else {
        for (int32_t row = y0; row < y1; ++row) {
            const size_t base = static_cast<size_t>(row) * t.cols;
            for (int32_t col = x0; col < x1; ++col) {
                t.tileIds32[base + col] = tileId;
            }
        }
    }
    bumpAfterBatchWrite(t, expected, grewStorage);
    return true;
}

void fillTile(Tilemap& t, uint32_t tileId) noexcept {
    if (t.cols == 0 || t.rows == 0) return;
    // Use gridRect for the semantic shortcut. The return value
    // is intentionally discarded: `fillTile` is defined to mean
    // "fill the grid if it exists", so a "false because fully OOB"
    // condition cannot arise by construction.
    (void)setTileRange(t, gridRect(t), tileId);
}

bool copyTileRange(Tilemap&       dst,
                   TileRect       dstRect,
                   const Tilemap& src,
                   TileCoord      srcOrigin) noexcept {
    if (dst.cols == 0 || dst.rows == 0) return false;
    if (isEmpty(dstRect))               return false;
    // Width-mismatch is the F-18 contract: refuse before any write.
    if (dst.mode != src.mode)           return false;
    if (src.cols == 0 || src.rows == 0) return false;

    // Clamp the destination rect to dst's grid. After this, dstRect
    // is fully inside dst. Preserve the requested origin so clipping
    // the destination's negative side advances the source origin by
    // the same amount (AH-2 / §13.37).
    const TileRect requestedDstRect = dstRect;
    dstRect = clampToGrid(dstRect, dst.cols, dst.rows);
    if (isEmpty(dstRect)) return false;

    // Use int64 intermediates: subtracting arbitrary int32 endpoints
    // in int32 space can overflow before either grid clamp applies.
    const int64_t dstW = static_cast<int64_t>(dstRect.x1) - dstRect.x0;
    const int64_t dstH = static_cast<int64_t>(dstRect.y1) - dstRect.y0;
    const int64_t srcX0 = static_cast<int64_t>(srcOrigin.x)
        + (static_cast<int64_t>(dstRect.x0) - requestedDstRect.x0);
    const int64_t srcY0 = static_cast<int64_t>(srcOrigin.y)
        + (static_cast<int64_t>(dstRect.y0) - requestedDstRect.y0);
    const int64_t srcX1 = srcX0 + dstW;
    const int64_t srcY1 = srcY0 + dstH;

    // Src clamp in `src` bounds [0, cols) x [0, rows). After this
    // we know which subset of cells have an actual source cell
    // to copy from.
    if (srcX1 <= 0 || srcY1 <= 0) return false;
    // TileCoord is int32, so coordinates above INT32_MAX cannot be
    // represented at the public read boundary even if the uint32 grid
    // dimensions are larger.
    constexpr int64_t kMaxAddressableExtent = int64_t{0x7FFFFFFF} + 1;
    const int64_t srcColsRaw = static_cast<int64_t>(src.cols);
    const int64_t srcRowsRaw = static_cast<int64_t>(src.rows);
    const int64_t srcCols = srcColsRaw > kMaxAddressableExtent
        ? kMaxAddressableExtent
        : srcColsRaw;
    const int64_t srcRows = srcRowsRaw > kMaxAddressableExtent
        ? kMaxAddressableExtent
        : srcRowsRaw;
    if (srcX0 >= srcCols) return false;
    if (srcY0 >= srcRows) return false;
    const int64_t readX0 = srcX0 < 0 ? 0 : srcX0;
    const int64_t readY0 = srcY0 < 0 ? 0 : srcY0;
    const int64_t readX1 = srcX1 > srcCols ? srcCols : srcX1;
    const int64_t readY1 = srcY1 > srcRows ? srcRows : srcY1;
    if (readX1 <= readX0 || readY1 <= readY0) return false;

    // Map the read span back onto dst: cells (readX0..readX1-1,
    // readY0..readY1-1) on src land at (readX0 - srcX0 + dstRect.x0
    // .. readX1 - srcX0 + dstRect.x0 - 1) on dst. The shift is
    // uniform in both axes.
    const int64_t dShiftCol = static_cast<int64_t>(dstRect.x0) - srcX0;
    const int64_t dShiftRow = static_cast<int64_t>(dstRect.y0) - srcY0;

    const size_t dExpected = static_cast<size_t>(dst.cols) * dst.rows;

    // First-write lazy-fill on dst uses dst.defaultTileId (NOT a
    // value sourced from `src`). Untouched cells on dst must read
    // as the dst's own default — same contract as `setTile` (§6.3).
    // The copy pass below overwrites only the cells inside the
    // effective rect; every other cell of dst stays at defaultTileId.
    const uint32_t fill = dst.mode == TileIdPackMode::Narrow16
        ? (dst.defaultTileId > 0xFFFFu ? uint32_t{0} : dst.defaultTileId)
        : dst.defaultTileId;
    bool grewStorage = false;
    if (!ensureFirstWriteLazyFill(dst, dExpected, fill, fill, grewStorage))
        return false;

    // A self-copy may overlap its source. Traverse against the translation
    // direction (memmove semantics) so a destination write cannot replace a
    // source cell before that cell has been read. Distinct maps keep the
    // normal ascending order.
    const bool selfCopy = &dst == &src;
    const bool reverseRows = selfCopy && dShiftRow > 0;
    const bool reverseCols = selfCopy && dShiftCol > 0;
    const int64_t rowCount = readY1 - readY0;
    const int64_t colCount = readX1 - readX0;
    for (int64_t rowOffset = 0; rowOffset < rowCount; ++rowOffset) {
        const int64_t row = reverseRows
            ? readY1 - 1 - rowOffset : readY0 + rowOffset;
        const int64_t dRow = row + dShiftRow;
        const size_t  dBase = static_cast<size_t>(dRow) * dst.cols;
        for (int64_t colOffset = 0; colOffset < colCount; ++colOffset) {
            const int64_t col = reverseCols
                ? readX1 - 1 - colOffset : readX0 + colOffset;
            const int64_t dCol = col + dShiftCol;
            const size_t  dIdx = dBase + static_cast<size_t>(dCol);
            // Read through Tilemap's lazy-storage contract. A source
            // resized but never materialized contributes defaultTileId
            // instead of indexing an empty vector (AH-4 / §13.37).
            const uint32_t sourceTile = src.getTile(TileCoord{
                static_cast<int32_t>(col),
                static_cast<int32_t>(row)});
            if (dst.mode == TileIdPackMode::Narrow16) {
                dst.tileIds16[dIdx] = sourceTile > 0xFFFFu
                    ? uint16_t{0}
                    : static_cast<uint16_t>(sourceTile);
            } else {
                dst.tileIds32[dIdx] = sourceTile;
            }
        }
    }
    bumpAfterBatchWrite(dst, dExpected, grewStorage);
    return true;
}

bool setTileRange(Tilemap&             t,
                  ayt::math::FVector2  worldMin,
                  ayt::math::FVector2  worldMax,
                  uint32_t             tileId) noexcept {
    // Phase 3E (§16.3): translate world AABB to cell rect, then
    // delegate to the cell-coord form. The pure-math
    // `aabbOverlappingCells` returns an unclamped rect; the
    // cell-coord `setTileRange` does its own clamp inside its
    // `isEmpty` guard, so an AABB that lies entirely below /
    // left of the grid (giving a rect with negative coords that
    // cannot collapse via clamping) becomes a cell-coord no-op
    // just like the inverse case. We also early-out on the pure
    // math's "AABB outside grid" case by checking the cell rect
    // before delegating — saves a function frame for the common
    // "AABB far away" miss.
    if (t.cols == 0 || t.rows == 0) return false;
    // cellOrigin defaults to (0, 0) at Phase 3E scope — the ECS
    // camera-aware path lands with the cross-module PR.
    ayt::math::FVector2 origin{0.0f, 0.0f};
    TileRect cells = aabbOverlappingCells(
        worldMin, worldMax, origin,
        static_cast<float>(t.tileWidth),
        static_cast<float>(t.tileHeight));
    if (isEmpty(cells)) return false;
    return setTileRange(t, cells, tileId);
}

} // namespace ayt::ay2d

#pragma once
// AY2D/TileMath.h — Phase 3E world↔cell coordinate math layer.
//
// design.md §16: pure-math helpers that translate between world
// (float) and cell (integer) coordinates. The layer is **pure
// math** — every OOB guard happens downstream at the
// `setTile` / `getTile` boundary. Helpers do NOT cache any state
// on `Tilemap`; consumers compose them as needed. World-coordinate map
// access uses the checked conversion so invalid input cannot alias a cell.
//
// World-space framing:
//   * `cellOrigin` is the world position of cell `(0, 0)`'s
//     corner. Default in the subsystem = `(0, 0)`; a Tilemap can
//     author a displaced `cellOrigin` directly.
//   * `cellSizeW` / `cellSizeH` are floats; real tilemaps hold
//     them as `uint32_t tileWidth` / `tileHeight` — the cast is
//     the caller's responsibility (matches the rest of §16).
//   * `cellToWorld` returns the **cell center**, not the corner,
//     so editor picks anchor on the visible square (R-3E.5).

#include <cmath>
#include <cstdint>
#include <limits>

#include "AYMath/MathTypes.h"

#include "AY2D/TileCoord.h"
#include "AY2D/TileRect.h"

namespace ayt::ay2d {

// Convert a world-space point to a cell coord. Floors both axes
// toward `-infinity` regardless of sign (R-3E.1). Does NOT clamp
// to grid bounds — callers route through `setTile` / `getTile`
// which inherit the existing OOB-drop + `defaultTileId` contract
// (design.md §6.3).
//
// Returns false and leaves `out` unchanged for invalid/non-finite inputs
// or an unrepresentable int32 result. A valid origin cell returns true.
[[nodiscard]] inline bool tryWorldToCell(
    ayt::math::FVector2 world,
    ayt::math::FVector2 cellOrigin,
    float               cellSizeW,
    float               cellSizeH,
    TileCoord&          out) noexcept {
    if (!std::isfinite(world.x) || !std::isfinite(world.y)
        || !std::isfinite(cellOrigin.x) || !std::isfinite(cellOrigin.y)
        || !std::isfinite(cellSizeW) || !std::isfinite(cellSizeH)
        || cellSizeW <= 0.0f || cellSizeH <= 0.0f) return false;
    // std::floor is the standard "round toward -infinity" primitive
    // in `<cmath>`. We keep the conversion explicit so the floor
    // is visible at the helper boundary (no operator overloading
    // hiding it). Negative results are allowed here; downstream
    // `setTile` / `getTile` drop them.
    const double lx = std::floor((static_cast<double>(world.x)
        - cellOrigin.x) / cellSizeW);
    const double ly = std::floor((static_cast<double>(world.y)
        - cellOrigin.y) / cellSizeH);
    constexpr double minCoord = static_cast<double>(
        (std::numeric_limits<int32_t>::min)());
    constexpr double maxCoord = static_cast<double>(
        (std::numeric_limits<int32_t>::max)());
    if (!std::isfinite(lx) || !std::isfinite(ly)
        || lx < minCoord || lx > maxCoord
        || ly < minCoord || ly > maxCoord) return false;
    const int32_t cx = static_cast<int32_t>(lx);
    const int32_t cy = static_cast<int32_t>(ly);
    out = TileCoord{cx, cy};
    return true;
}

// Legacy value-returning helper. Invalid inputs return TileCoord{0, 0};
// use tryWorldToCell when that sentinel could name a valid grid cell.
[[nodiscard]] inline TileCoord worldToCell(
    ayt::math::FVector2 world,
    ayt::math::FVector2 cellOrigin,
    float               cellSizeW,
    float               cellSizeH) noexcept {
    TileCoord result{};
    (void)tryWorldToCell(world, cellOrigin, cellSizeW, cellSizeH, result);
    return result;
}

// Convert a cell coord to the world-space point at its **center**
// (R-3E.5). The center is inside the cell interior, so a
// `worldToCell(cellToWorld(c))` round-trip stays at `c`. (Editor
// picks on cell edges exhibit the typical half-pixel variation
// that matches Unity / SDL_RectF convention.)
//
// `cellSizeW == 0` returns `cellOrigin` (R-3E.6).
[[nodiscard]] inline ayt::math::FVector2 cellToWorld(
    TileCoord           cell,
    ayt::math::FVector2 cellOrigin,
    float               cellSizeW,
    float               cellSizeH) noexcept {
    if (cellSizeW <= 0.0f || cellSizeH <= 0.0f) return cellOrigin;
    // Center of cell (cx, cy) sits at
    //   cellOrigin + (cx + 0.5) * cellSize
    // The `+ 0.5f` is the half-cell offset; together with `floor`
    // in `worldToCell` it gives the editor pick a deterministic
    // anchor.
    const float wx = cellOrigin.x
        + (static_cast<float>(cell.x) + 0.5f) * cellSizeW;
    const float wy = cellOrigin.y
        + (static_cast<float>(cell.y) + 0.5f) * cellSizeH;
    return ayt::math::FVector2{wx, wy};
}

// Convert a world-space AABB to the half-open `[x0, x1) x
// [y0, y1)` cell rect that touches it. Returns `TileRect{}` if
// the AABB is degenerate (`worldMax <= worldMin`) or an input/end cell
// cannot be represented in int32 (R-3E.3 / R-3E.4).
//
// The pure-math variant leaves the cell extent unclamped; the
// caller clamps with `clampToGrid(rect, cols, rows)` when a
// `Tilemap` is involved (already ships from Phase 3D).
[[nodiscard]] inline TileRect aabbOverlappingCells(
    ayt::math::FVector2 worldMin,
    ayt::math::FVector2 worldMax,
    ayt::math::FVector2 cellOrigin,
    float               cellSizeW,
    float               cellSizeH) noexcept {
    if (!std::isfinite(worldMin.x) || !std::isfinite(worldMin.y)
        || !std::isfinite(worldMax.x) || !std::isfinite(worldMax.y)
        || !std::isfinite(cellOrigin.x) || !std::isfinite(cellOrigin.y)
        || !std::isfinite(cellSizeW) || !std::isfinite(cellSizeH)
        || cellSizeW <= 0.0f || cellSizeH <= 0.0f) return TileRect{};
    if (worldMax.x <= worldMin.x)             return TileRect{};
    if (worldMax.y <= worldMin.y)             return TileRect{};

    // Floor worldMin's axes (lowest cell the AABB touches) and
    // ceil worldMax's axes (one past the highest cell).
    const double lX0 = (static_cast<double>(worldMin.x)
        - cellOrigin.x) / cellSizeW;
    const double lY0 = (static_cast<double>(worldMin.y)
        - cellOrigin.y) / cellSizeH;
    const double lX1 = (static_cast<double>(worldMax.x)
        - cellOrigin.x) / cellSizeW;
    const double lY1 = (static_cast<double>(worldMax.y)
        - cellOrigin.y) / cellSizeH;
    const double startX = std::floor(lX0);
    const double startY = std::floor(lY0);
    // ceilf-style upper bound: `floor(x)` for the strict upper
    // edge. We want the cell coord one past the last cell the
    // AABB touches, i.e. ceil(lX1) with the half-open
    // `[x0, x1)` interpretation.
    const double endX = std::ceil(lX1);
    const double endY = std::ceil(lY1);
    constexpr double minCoord = static_cast<double>(
        (std::numeric_limits<int32_t>::min)());
    constexpr double maxCoord = static_cast<double>(
        (std::numeric_limits<int32_t>::max)());
    if (!std::isfinite(startX) || !std::isfinite(startY)
        || !std::isfinite(endX) || !std::isfinite(endY)
        || startX < minCoord || startX > maxCoord
        || startY < minCoord || startY > maxCoord
        || endX < minCoord || endX > maxCoord
        || endY < minCoord || endY > maxCoord) return TileRect{};

    const int32_t x0 = static_cast<int32_t>(startX);
    const int32_t y0 = static_cast<int32_t>(startY);
    const int32_t x1 = static_cast<int32_t>(endX);
    const int32_t y1 = static_cast<int32_t>(endY);

    TileRect r{x0, y0, x1, y1};
    if (isEmpty(r)) return TileRect{};
    return r;
}

// Read-side guard. "Is this cell inside the grid?" — same as
// `Tilemap::isInRange(cell)` but free-standing so it can be
// called without a `Tilemap` instance (Phase 5 collision
// probes land here; Phase 6 perf pre-cull uses it to skip
// cells before hitting `getTile`).
[[nodiscard]] constexpr bool isCellInWorldBounds(
    TileCoord cell,
    uint32_t  cols,
    uint32_t  rows) noexcept {
    if (cell.x < 0 || cell.y < 0)              return false;
    return static_cast<uint32_t>(cell.x) < cols
        && static_cast<uint32_t>(cell.y) < rows;
}

} // namespace ayt::ay2d

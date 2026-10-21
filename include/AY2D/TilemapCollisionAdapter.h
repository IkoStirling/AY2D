#pragma once
// AY2D/TilemapCollisionAdapter.h — Phase 5 concrete adapter.
//
// design.md §8.1 + §11 Phase 5 row: the in-AY2D `TilemapCollisionQueryAdapter`
// is the only concrete implementation of `ITileCollisionQuery` AY2D ships.
// It delegates `flagsAt` to `Tilemap::flagsAtRaw` (which Phase 5 fixes to
// return `CollisionFlags::Empty` for cells with no per-tile flag data).
// `raycast` is the in-module geometry-only tile-grid walker; the
// consumer-side collision resolver remains a cross-module concern
// (§4.2.1 to AYPhysics maintainer).
//
// Lifetime: the adapter holds a reference to a `Tilemap`. The caller
// (e.g. an ECS system or test) MUST guarantee the tilemap outlives the
// adapter. The adapter is non-owning; `release()` does nothing.

#include "AY2D/TileCollision.h"
#include "AY2D/Tilemap.h"

#include <vector>

namespace ayt::ay2d {

struct TileOverlapHit2D {
    bool hit = false;
    TileCoord cell{};
    uint32_t tileId = 0u;
    CollisionFlags flags = CollisionFlags::None;
};

struct TileSweepHit2D {
    bool hit = false;
    float fraction = 0.0f;
    TileCoord cell{};
    uint32_t tileId = 0u;
    CollisionFlags flags = CollisionFlags::None;
    ayt::math::FVector2 center{};
    ayt::math::FVector2 normal{};
};

class TilemapCollisionQueryAdapter final : public ITileCollisionQuery {
public:
    explicit TilemapCollisionQueryAdapter(const Tilemap& map) noexcept
        : _map(&map) {}

    ~TilemapCollisionQueryAdapter() override = default;

    TilemapCollisionQueryAdapter(const TilemapCollisionQueryAdapter&) = delete;
    TilemapCollisionQueryAdapter& operator=(const TilemapCollisionQueryAdapter&) = delete;

    // §8.1: delegates to `Tilemap::flagsAtRaw`. Out-of-range cells
    // collapse to `CollisionFlags::Empty` because `flagsAtRaw`
    // ignores the `cell` argument today (Phase 5 placeholder body).
    [[nodiscard]] CollisionFlags flagsAt(TileCoord cell) const noexcept override;

    // §8.1 default impl: `flagsAt(c) != CollisionFlags::Empty`.
    // Inherited from `ITileCollisionQuery`; not overridden here.

    // §8.1 + §13.35: 2D Amanatides-Woo DDA walker (in-AY2D,
    // geometry-only, no resolver per §8.2). Walks the tile grid
    // from `worldToCell(ray.origin)` toward `ray.direction`,
    // advancing one cell per dominant-axis boundary crossing.
    // The first cell where `flagsAtRaw(c) != CollisionFlags::Empty`
    // (L-3D-1 — matches default `isBlocked` per §13.PF C6-R1)
    // terminates the walk and fills `RaycastHit2D`.
    //
    // t semantics (L-3D-2): the returned `hit.t` is along the
    // ORIGINAL `ray.direction` (pre-normalization), so
    // `pointAt(t) == origin + t * direction` always holds
    // (matches §8.1 Ray2D doc). The walker normalizes
    // internally for DDA bookkeeping.
    //
    // tMin semantics (L-3D-5): cells whose entry-t < `ray.tMin`
    // are skipped without flag test (the origin cell is always
    // tested; if it is solid, the reported `t` is `tMin`).
    //
    // maxDistance: hard cutoff (L-3D-6). A hit whose entry t
    // exceeds `maxDistance` is reported as no-hit; `t ==
    // maxDistance` is inclusive.
    //
    // Degenerate `ray.direction == (0, 0)`: returns the no-hit
    // sentinel (L-3D-3).
    // Non-finite inputs, negative distances, and grid dimensions beyond
    // TileCoord's int32 range also return no-hit without narrowing to int32.
    //
    // Origin OOB: intersects the ray with the grid AABB and starts
    // from the true entry cell; a ray pointing away misses
    // (L-3D-4-R1 / §13.37 AH-7).
    //
    // Pure CPU geometry. No allocation. No bgfx. No cross-module
    // PR for this slice (D3 in-AY2D; the resolver consumer
    // remains §4.2.1).
    [[nodiscard]] RaycastHit2D raycast(Ray2D ray, float maxDistance) const noexcept override;
    [[nodiscard]] RaycastHit2D raycast(
        Ray2D ray, float maxDistance,
        CollisionFlags mask) const noexcept override;

    /** Collect masked ray hits in grid traversal order, nearest first.
     * Corner ties follow the ray walker's X-before-Y rule. A valid miss or
     * empty mask succeeds with an empty result. Invalid ray/map, maxHits
     * outside 1..4096, overflow or allocation failure return false and
     * clear out. Distances use the original unnormalized ray direction.
     */
    [[nodiscard]] bool raycastAll(
        Ray2D ray, float maxDistance, std::vector<RaycastHit2D>& out,
        CollisionFlags mask = kAnyCollisionFlags,
        uint32_t maxHits = 256u) const noexcept;

    // Read-only half-open world AABB query. Returns the first matching tile
    // in ascending row/column order, including its effective tile ID and
    // collision flags. Invalid bounds, an empty mask, or no collision returns
    // the default no-hit result. This is discrete overlap, not a sweep.
    [[nodiscard]] TileOverlapHit2D overlapAabb(
        ayt::math::FVector2 worldMin,
        ayt::math::FVector2 worldMax,
        CollisionFlags mask = kAnyCollisionFlags) const noexcept;

    /** Collect every masked tile in a half-open world AABB in row/column order.
     * A valid empty region returns true with an empty result. Invalid bounds,
     * unavailable map, maxHits outside 1..4096, overflow or allocation failure
     * return false and clear out; no partial list escapes. Read-only CPU query.
     */
    [[nodiscard]] bool overlapAabbAll(
        ayt::math::FVector2 worldMin,
        ayt::math::FVector2 worldMax,
        std::vector<TileOverlapHit2D>& out,
        CollisionFlags mask = kAnyCollisionFlags,
        uint32_t maxHits = 256u) const noexcept;

    // Sweep a half-open world AABB over finite XY displacement. Reports the
    // first masked cell, its tile ID, fraction, moving-box center and cardinal
    // entry normal; initial strict overlap has fraction/normal zero. Invalid
    // input returns no hit. This query does not resolve collision response.
    [[nodiscard]] TileSweepHit2D sweepAabb(
        ayt::math::FVector2 worldMin,
        ayt::math::FVector2 worldMax,
        ayt::math::FVector2 displacement,
        CollisionFlags mask = kAnyCollisionFlags) const noexcept;

    /** Collect every masked cell touched by a moving AABB, ordered by contact
     * fraction then row/column. Initial strict overlaps have fraction zero;
     * endpoint contact is included. Valid empty queries return true with an
     * empty result. Invalid input, maxHits outside 1..4096, overflow or
     * allocation failure return false and clear out. No collision response.
     */
    [[nodiscard]] bool sweepAabbAll(
        ayt::math::FVector2 worldMin,
        ayt::math::FVector2 worldMax,
        ayt::math::FVector2 displacement,
        std::vector<TileSweepHit2D>& out,
        CollisionFlags mask = kAnyCollisionFlags,
        uint32_t maxHits = 256u) const noexcept;

    // Re-target the adapter at a different tilemap. The previous
    // tilemap is not modified (this is a pointer swap, not a copy).
    // `nullptr` is rejected — the adapter always references a real
    // tilemap; "no collision surface" is expressed via the
    // tilemap's own load state.
    void setTilemap(const Tilemap& map) noexcept { _map = &map; }
    [[nodiscard]] const Tilemap* tilemap() const noexcept { return _map; }

private:
    const Tilemap* _map;
};

} // namespace ayt::ay2d

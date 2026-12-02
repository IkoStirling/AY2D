// Test_TileCollisionQuery.cpp — Phase 5 collision types + adapter tests.
//
// design.md §8.1 + §13.13 (Phase 5 changelog) + §13.PF
// pre-flight retractions:
//   * C6 / `flagsAtRaw` Empty regression: body now returns
//     `CollisionFlags::Empty` (1<<6) not `None` (0).
//   * C6 / default `isBlocked` formula: `flagsAt(c) != Empty`.
//   * C8 / `TileCoord` round-trip: the shipped interface uses
//     `TileCoord` (consistent with all AY2D code).
//
// All assertions are pure CPU, no bgfx, no cross-module deps.

#include "AY2D/TileCollision.h"
#include "AY2D/Tilemap.h"
#include "AY2D/TilemapCollisionAdapter.h"

#include "AYTest.h"

#include <limits>

using namespace ayt::ay2d;

TEST_SUITE(TileCollisionQuerySuite)

    TEST_CASE(Ray2DPointAtParametrics) {
        // §8.1 doc: `pointAt(t)` returns `origin + t * direction`.
        Ray2D r;
        r.origin    = {1.0f, 2.0f};
        r.direction = {3.0f, 4.0f};
        CHECK_TRUE(r.pointAt(0.0f).x == 1.0f && r.pointAt(0.0f).y == 2.0f);
        CHECK_TRUE(r.pointAt(1.0f).x == 4.0f && r.pointAt(1.0f).y == 6.0f);
        CHECK_TRUE(r.pointAt(0.5f).x == 2.5f && r.pointAt(0.5f).y == 4.0f);
        // t < 0 still works (no clamp; doc says caller is
        // responsible for `t >= tMin`).
        CHECK_TRUE(r.pointAt(-1.0f).x == -2.0f && r.pointAt(-1.0f).y == -2.0f);
    }

    TEST_CASE(RaycastHit2DDefaultIsNoHit) {
        // §8.1: default `hit=false`, `t=0`, no cell, no flags,
        // no point. The "no hit" sentinel.
        RaycastHit2D hit;
        CHECK_FALSE(hit.hit);
        CHECK_INT_EQ(static_cast<int>(hit.t), 0);
        CHECK_TRUE(hit.cell.x == 0 && hit.cell.y == 0);
        CHECK_TRUE(hit.flags == CollisionFlags::None);
        CHECK_TRUE(hit.point.x == 0.0f && hit.point.y == 0.0f);
    }

    TEST_CASE(AdapterFlagsAtEmptyAndIsBlockedFalse) {
        // §8.1 + §13.PF (C6): `flagsAtRaw` returns Empty; the
        // adapter's `flagsAt` mirrors that; the inherited
        // default `isBlocked` returns `false` because
        // `Empty != Empty` is false.
        Tilemap m;
        m.cols = 4;
        m.rows = 4;
        m.mode = TileIdPackMode::Narrow16;
        TilemapCollisionQueryAdapter adapter(m);
        CHECK_TRUE(adapter.flagsAt(TileCoord{0, 0}) == CollisionFlags::Empty);
        CHECK_FALSE(adapter.isBlocked(TileCoord{0, 0}));
        CHECK_FALSE(adapter.isBlocked(TileCoord{3, 3}));
    }

    TEST_CASE(FlagsAtRawReturnsEmptyNotNone) {
        // §13.PF regression: `Tilemap::flagsAtRaw` body MUST
        // return `CollisionFlags::Empty` (1<<6 = 64), not
        // `CollisionFlags::None` (0). The pre-Phase-5 body
        // returned 0, which §8.1 explicitly forbids ("None MUST
        // NOT be used to mean 'empty'").
        Tilemap m;
        m.cols = 2;
        m.rows = 2;
        CHECK_INT_EQ(m.flagsAtRaw(TileCoord{0, 0}), 1u << 6);
        CHECK_INT_EQ(m.flagsAtRaw(TileCoord{99, 99}), 1u << 6);  // OOB cell also Empty
        // And the value is NOT zero (None sentinel is reserved
        // for "unset / unknown"; never for "no flag data").
        CHECK_TRUE(m.flagsAtRaw(TileCoord{0, 0}) != 0u);
    }

    TEST_CASE(TileCoordRoundTrip) {
        // §13.PF (C8): shipped interface uses `TileCoord`
        // (consistent with all AY2D code) not `IVector2`. Verify
        // the round-trip preserves the int32 fields.
        Tilemap m;
        m.cols = 100;
        m.rows = 100;
        TilemapCollisionQueryAdapter adapter(m);
        const TileCoord c{42, -7};
        // `flagsAt` accepts the TileCoord and returns Empty.
        CHECK_TRUE(adapter.flagsAt(c) == CollisionFlags::Empty);
        // `isBlocked` is `flagsAt(c) != Empty` — so for any
        // TileCoord the answer is false today.
        CHECK_FALSE(adapter.isBlocked(c));
    }

    TEST_CASE(AdapterOutOfRangeCellReturnsEmpty) {
        // `flagsAtRaw` ignores the cell argument today (Phase 5
        // placeholder body). Adapter must not crash on OOB and
        // must return Empty.
        Tilemap m;
        m.cols = 2;
        m.rows = 2;
        TilemapCollisionQueryAdapter adapter(m);
        // Out-of-range cells.
        CHECK_TRUE(adapter.flagsAt(TileCoord{-1, -1}) == CollisionFlags::Empty);
        CHECK_TRUE(adapter.flagsAt(TileCoord{99, 99}) == CollisionFlags::Empty);
        CHECK_FALSE(adapter.isBlocked(TileCoord{-1, -1}));
    }

    // ------------------------------------------------------------------
    // D3 (§13.35) raycast walker test matrix. The 5 cases below are
    // the reshape of `AdapterRaycastAlwaysMiss` (positive baseline) +
    // 4 cardinal-direction positive cases.
    // ------------------------------------------------------------------

    TEST_CASE(AdapterRaycastHitsSolidCellEast) {
        // D3 L-3D-1/L-3D-2/L-3D-4 positive baseline. 4x4 grid,
        // tile 7 at cell(2,1). Ray east from cell(0,1) center
        // walks through (1,1) (empty), enters (2,1) (solid).
        // cellToWorld({0,1}) = (16, 48) (cell center).
        Tilemap m;
        m.cols = 4;
        m.rows = 4;
        m.tileWidth = 32;
        m.tileHeight = 32;
        m.setTile(TileCoord{2, 1}, 7u);
        m.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter adapter(m);
        Ray2D r;
        r.origin    = {16.0f, 48.0f}; // cell (0,1) center
        r.direction = {1.0f, 0.0f};   // east
        r.tMin      = 0.0f;
        RaycastHit2D hit = adapter.raycast(r, /*maxDistance=*/1000.0f);
        CHECK_TRUE(hit.hit);
        CHECK_TRUE(hit.cell.x == 2 && hit.cell.y == 1);
        CHECK_TRUE(hit.flags == CollisionFlags::Solid);
        CHECK_FLOAT_EQ(hit.t, 32.0f * 1.5f, 1e-6f); // 1.5 cells east
        CHECK_FLOAT_EQ(hit.point.x, 32.0f * 2.0f, 1e-6f); // entry to cell (2,1)
        CHECK_FLOAT_EQ(hit.point.y, 48.0f, 1e-6f);
    }

    TEST_CASE(AdapterRaycastHitsSolidCellWest) {
        // D3 L-3D-1/L-3D-2 mirror of east. 4x4 grid, tile 7 at
        // cell(1,1). Ray west from cell(2,1) center enters
        // cell(1,1) immediately at the next boundary.
        // cellToWorld({2,1}) = (80, 48). Cell(1,1) east boundary
        // x=64 is 16 units west of origin (heading west).
        Tilemap m;
        m.cols = 4;
        m.rows = 4;
        m.tileWidth = 32;
        m.tileHeight = 32;
        m.setTile(TileCoord{1, 1}, 7u);
        m.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter adapter(m);
        Ray2D r;
        r.origin    = {80.0f, 48.0f}; // cell (2,1) center
        r.direction = {-1.0f, 0.0f};  // west
        r.tMin      = 0.0f;
        RaycastHit2D hit = adapter.raycast(r, /*maxDistance=*/1000.0f);
        CHECK_TRUE(hit.hit);
        CHECK_TRUE(hit.cell.x == 1 && hit.cell.y == 1);
        CHECK_TRUE(hit.flags == CollisionFlags::Solid);
        // t = 16 (boundary x=64 is 16 units west along direction (-1,0)).
        CHECK_FLOAT_EQ(hit.t, 16.0f, 1e-6f);
        CHECK_FLOAT_EQ(hit.point.x, 64.0f, 1e-6f); // boundary at x=64
        CHECK_FLOAT_EQ(hit.point.y, 48.0f, 1e-6f);
    }

    TEST_CASE(AdapterRaycastHitsSolidCellSouth) {
        // D3 L-3D-1/L-3D-2. 4x4 grid, tile 7 at cell(1,2). Ray
        // south (positive y) from cell(1,0) center walks
        // through (1,1) (empty), enters (1,2) (solid).
        // cellToWorld({1,0}) = (48, 16).
        Tilemap m;
        m.cols = 4;
        m.rows = 4;
        m.tileWidth = 32;
        m.tileHeight = 32;
        m.setTile(TileCoord{1, 2}, 7u);
        m.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter adapter(m);
        Ray2D r;
        r.origin    = {48.0f, 16.0f}; // cell (1,0) center
        r.direction = {0.0f, 1.0f};   // south (positive y)
        r.tMin      = 0.0f;
        RaycastHit2D hit = adapter.raycast(r, /*maxDistance=*/1000.0f);
        CHECK_TRUE(hit.hit);
        CHECK_TRUE(hit.cell.x == 1 && hit.cell.y == 2);
        CHECK_TRUE(hit.flags == CollisionFlags::Solid);
        CHECK_FLOAT_EQ(hit.t, 32.0f * 1.5f, 1e-6f); // 1.5 cells south
        CHECK_FLOAT_EQ(hit.point.x, 48.0f, 1e-6f);
        CHECK_FLOAT_EQ(hit.point.y, 32.0f * 2.0f, 1e-6f); // boundary y=64
    }

    TEST_CASE(AdapterRaycastHitsSolidCellNorth) {
        // D3 L-3D-1/L-3D-2. 4x4 grid, tile 7 at cell(1,1). Ray
        // north (negative y) from cell(1,2) center enters
        // cell(1,1) immediately at the next boundary.
        // cellToWorld({1,2}) = (48, 80). Cell(1,2) north boundary
        // y=64 is 16 units north of origin (heading north).
        Tilemap m;
        m.cols = 4;
        m.rows = 4;
        m.tileWidth = 32;
        m.tileHeight = 32;
        m.setTile(TileCoord{1, 1}, 7u);
        m.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter adapter(m);
        Ray2D r;
        r.origin    = {48.0f, 80.0f}; // cell (1,2) center
        r.direction = {0.0f, -1.0f};  // north (negative y)
        r.tMin      = 0.0f;
        RaycastHit2D hit = adapter.raycast(r, /*maxDistance=*/1000.0f);
        CHECK_TRUE(hit.hit);
        CHECK_TRUE(hit.cell.x == 1 && hit.cell.y == 1);
        CHECK_TRUE(hit.flags == CollisionFlags::Solid);
        // t = 16 (boundary y=64 is 16 units along direction (0,-1)).
        CHECK_FLOAT_EQ(hit.t, 16.0f, 1e-6f);
        CHECK_FLOAT_EQ(hit.point.x, 48.0f, 1e-6f);
        CHECK_FLOAT_EQ(hit.point.y, 64.0f, 1e-6f); // boundary y=64
    }

    TEST_CASE(AdapterRaycastHitsDiagonal_NE) {
        // D3 L-3D-1/L-3D-2. Diagonal NE. 8x8 grid, tile 7 at
        // cell(3,3). Ray NE (unit) from cell(0,0) center.
        // Tie-break between x and y crossings is intentionally
        // NOT locked (no L-3D-7); the test asserts hit-cell is
        // among { (2,3), (3,2), (3,3) } which the walker may
        // reach depending on implementation choice. We require
        // that SOME solid cell is hit and the reported `t`
        // matches `pointAt(t) == origin + t * direction` (L-3D-2).
        // cellToWorld({0,0}) = (16, 16).
        Tilemap m;
        m.cols = 8;
        m.rows = 8;
        m.tileWidth = 32;
        m.tileHeight = 32;
        m.setTile(TileCoord{3, 3}, 7u);
        m.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter adapter(m);
        Ray2D r;
        r.origin    = {16.0f, 16.0f}; // cell (0,0) center
        r.direction = {1.0f, 1.0f};   // NE (unit length)
        r.tMin      = 0.0f;
        RaycastHit2D hit = adapter.raycast(r, /*maxDistance=*/1000.0f);
        CHECK_TRUE(hit.hit);
        CHECK_TRUE(hit.flags == CollisionFlags::Solid);
        // Cell must be one of the cells whose boundary the ray
        // crosses before reaching (3,3).
        const int x = hit.cell.x;
        const int y = hit.cell.y;
        CHECK_TRUE((x == 2 && y == 3) || (x == 3 && y == 2) || (x == 3 && y == 3));
        // L-3D-2: pointAt(t) == origin + t * direction.
        const float px = r.origin.x + hit.t * r.direction.x;
        const float py = r.origin.y + hit.t * r.direction.y;
        CHECK_FLOAT_EQ(hit.point.x, px, 1e-6f);
        CHECK_FLOAT_EQ(hit.point.y, py, 1e-6f);
    }

    TEST_CASE(AdapterRaycastHitPointIsBoundaryNotCellCenter) {
        // D3 L-3D-2. East ray hits cell(2,1). The reported
        // `hit.point.x` must be the boundary x=64, NOT the
        // cell-center x=80 (= cellToWorld({2,1}).x).
        // cellToWorld({0,1}) = (16, 48) — origin.
        Tilemap m;
        m.cols = 4;
        m.rows = 4;
        m.tileWidth = 32;
        m.tileHeight = 32;
        m.setTile(TileCoord{2, 1}, 7u);
        m.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter adapter(m);
        Ray2D r;
        r.origin    = {16.0f, 48.0f};
        r.direction = {1.0f, 0.0f};
        r.tMin      = 0.0f;
        RaycastHit2D hit = adapter.raycast(r, /*maxDistance=*/1000.0f);
        CHECK_TRUE(hit.hit);
        CHECK_FLOAT_EQ(hit.point.x, 32.0f * 2.0f, 1e-6f); // boundary
        // Cell-center x for (2,1) is 80; we are explicitly NOT there.
        CHECK_TRUE(hit.point.x != 32.0f * 2.5f);
        CHECK_FLOAT_EQ(hit.point.y, 48.0f, 1e-6f);
    }

    TEST_CASE(AdapterRaycastMissesWhenNoSolidInPath) {
        // D3 L-3D-1 (no-hit). 4x4 grid with no blocked tiles;
        // ray east from cell(0,0) center exits the grid at
        // x=128 without hitting anything.
        Tilemap m;
        m.cols = 4;
        m.rows = 4;
        m.tileWidth = 32;
        m.tileHeight = 32;
        TilemapCollisionQueryAdapter adapter(m);
        Ray2D r;
        r.origin    = {16.0f, 16.0f};
        r.direction = {1.0f, 0.0f};
        r.tMin      = 0.0f;
        RaycastHit2D hit = adapter.raycast(r, /*maxDistance=*/1000.0f);
        CHECK_FALSE(hit.hit);
        // No-hit sentinel per L-3D-3 / §13.13 case 5 retention.
        CHECK_TRUE(hit.flags == CollisionFlags::None);
        CHECK_INT_EQ(static_cast<int>(hit.t), 0);
    }

    TEST_CASE(AdapterRaycastRespectsMaxDistanceCutoff) {
        // D3 L-3D-6. 4x4 grid, tile 7 at cell(3,1). Ray east
        // from cell(0,1) center = (16, 48). Cell(3,1) entry t
        // = 2.5 cells * 32 = 80.0f. maxDistance = 50.0f;
        // walker must stop before reaching (3,1).
        Tilemap m;
        m.cols = 4;
        m.rows = 4;
        m.tileWidth = 32;
        m.tileHeight = 32;
        m.setTile(TileCoord{3, 1}, 7u);
        m.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter adapter(m);
        Ray2D r;
        r.origin    = {16.0f, 48.0f};
        r.direction = {1.0f, 0.0f};
        r.tMin      = 0.0f;
        RaycastHit2D hit = adapter.raycast(r, /*maxDistance=*/50.0f);
        CHECK_FALSE(hit.hit);
        CHECK_TRUE(hit.flags == CollisionFlags::None);
    }

    TEST_CASE(AdapterRaycastHonorsTMinSkipsLeadingCell) {
        // D3 L-3D-5. 4x4 grid, tile 7 at cell(1,1). East ray
        // from cell(0,1) center = (16, 48) would normally
        // hit cell(1,1) at t=32.0f. Setting tMin = 100.0f
        // makes the walker skip cell (1,1) without testing.
        // Ray then walks (2,1) (empty), (3,1) (empty), exits
        // grid → no-hit.
        Tilemap m;
        m.cols = 4;
        m.rows = 4;
        m.tileWidth = 32;
        m.tileHeight = 32;
        m.setTile(TileCoord{1, 1}, 7u);
        m.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter adapter(m);
        Ray2D r;
        r.origin    = {16.0f, 48.0f};
        r.direction = {1.0f, 0.0f};
        r.tMin      = 100.0f;
        RaycastHit2D hit = adapter.raycast(r, /*maxDistance=*/1000.0f);
        CHECK_FALSE(hit.hit);
        CHECK_TRUE(hit.flags == CollisionFlags::None);
        // Sanity: with tMin=0 the same setup DOES hit. Verify
        // the tMin path is the discriminator.
        r.tMin = 0.0f;
        RaycastHit2D hitNoTMin = adapter.raycast(r, /*maxDistance=*/1000.0f);
        CHECK_TRUE(hitNoTMin.hit);
    }

    TEST_CASE(AdapterRaycastDegenerateDirectionReturnsSentinel) {
        // D3 L-3D-3. Degenerate (0,0) direction → no-hit
        // sentinel immediately (no progress possible).
        Tilemap m;
        m.cols = 4;
        m.rows = 4;
        m.tileWidth = 32;
        m.tileHeight = 32;
        m.setTile(TileCoord{2, 1}, 7u);
        m.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter adapter(m);
        Ray2D r;
        r.origin    = {16.0f, 16.0f}; // cell (0,0) center
        r.direction = {0.0f, 0.0f};   // degenerate
        r.tMin      = 0.0f;
        RaycastHit2D hit = adapter.raycast(r, /*maxDistance=*/1000.0f);
        CHECK_FALSE(hit.hit);
        CHECK_INT_EQ(static_cast<int>(hit.t), 0);
        CHECK_TRUE(hit.flags == CollisionFlags::None);
    }

    TEST_CASE(AdapterRaycastOobOriginPointingAwayMisses) {
        Tilemap m;
        m.cols = 4;
        m.rows = 4;
        m.tileWidth = 32;
        m.tileHeight = 32;
        m.setTile(TileCoord{0, 0}, 7u);
        m.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter adapter(m);

        Ray2D r;
        r.origin = {-100.0f, 16.0f};
        r.direction = {-1.0f, 0.0f};
        const RaycastHit2D hit = adapter.raycast(r, 1000.0f);
        CHECK_FALSE(hit.hit);
        CHECK_TRUE(hit.flags == CollisionFlags::None);
    }

    TEST_CASE(AdapterRaycastOobOriginReportsTrueGridEntry) {
        Tilemap m;
        m.cols = 4;
        m.rows = 4;
        m.tileWidth = 32;
        m.tileHeight = 32;
        m.setTile(TileCoord{0, 0}, 7u);
        m.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter adapter(m);

        Ray2D r;
        r.origin = {-100.0f, 16.0f};
        r.direction = {1.0f, 0.0f};
        const RaycastHit2D hit = adapter.raycast(r, 1000.0f);
        CHECK_TRUE(hit.hit);
        CHECK_TRUE(hit.cell.x == 0 && hit.cell.y == 0);
        CHECK_FLOAT_EQ(hit.t, 100.0f, 1e-6f);
        CHECK_FLOAT_EQ(hit.point.x, 0.0f, 1e-6f);
        CHECK_FLOAT_EQ(hit.point.y, 16.0f, 1e-6f);
    }

    TEST_CASE(AdapterRaycastRejectsInvalidFloatingInputsAndGrid) {
        Tilemap map;
        map.cols = 4u;
        map.rows = 4u;
        map.tileWidth = map.tileHeight = 32u;
        map.setTile(TileCoord{0, 0}, 7u);
        map.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter query(map);
        Ray2D ray;
        ray.origin = {16.0f, 16.0f};
        ray.direction = {1.0f, 0.0f};
        const float nan = (std::numeric_limits<float>::quiet_NaN)();
        const float inf = (std::numeric_limits<float>::infinity)();

        CHECK_FALSE(query.raycast(ray, nan).hit);
        CHECK_FALSE(query.raycast(ray, -1.0f).hit);
        ray.tMin = -1.0f;
        CHECK_FALSE(query.raycast(ray, 100.0f).hit);
        ray.tMin = inf;
        CHECK_FALSE(query.raycast(ray, 100.0f).hit);
        ray.tMin = 0.0f;
        ray.origin.x = nan;
        CHECK_FALSE(query.raycast(ray, 100.0f).hit);
        ray.origin = {16.0f, 16.0f};
        ray.direction.y = inf;
        CHECK_FALSE(query.raycast(ray, 100.0f).hit);
        ray.direction = {1.0f, 0.0f};
        map.cellOrigin.y = nan;
        CHECK_FALSE(query.raycast(ray, 100.0f).hit);
        map.cellOrigin.y = 0.0f;
        map.cols = static_cast<uint32_t>((std::numeric_limits<int32_t>::max)()) + 1u;
        CHECK_FALSE(query.raycast(ray, 100.0f).hit);
    }

    TEST_CASE(AdapterRaycastDistantOriginAndUpperParallelBoundary) {
        Tilemap map;
        map.cols = 4u;
        map.rows = 4u;
        map.tileWidth = map.tileHeight = 32u;
        map.setTile(TileCoord{0, 0}, 7u);
        map.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter query(map);
        Ray2D ray;
        ray.origin = {-1.0e9f, 16.0f};
        ray.direction = {1.0f, 0.0f};
        const RaycastHit2D distant = query.raycast(ray, 1.0e9f + 1000.0f);
        CHECK_TRUE(distant.hit);
        CHECK_TRUE(distant.cell.x == 0 && distant.cell.y == 0);

        ray.origin = {128.0f, 16.0f};
        ray.direction = {0.0f, 1.0f};
        CHECK_FALSE(query.raycast(ray, 100.0f).hit);
        ray.origin = {1.0e30f, 16.0f};
        ray.direction = {-1.0f, 0.0f};
        CHECK_FALSE(query.raycast(ray, 1000.0f).hit);
    }

    TEST_CASE(AdapterRaycastFromExclusiveMapEdgesOnlyHitsWhenEntering) {
        Tilemap map;
        map.cols = map.rows = 1;
        map.tileWidth = map.tileHeight = 16;
        map.setTile(TileCoord{0, 0}, 7u);
        map.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter query(map);

        Ray2D ray;
        ray.origin = {16.0f, 8.0f};
        ray.direction = {1.0f, 0.0f};
        std::vector<RaycastHit2D> hits;
        CHECK_FALSE(query.raycast(ray, 20.0f).hit);
        CHECK_TRUE(query.raycastAll(ray, 20.0f, hits));
        CHECK(hits.empty());

        ray.direction = {-1.0f, 0.0f};
        const auto enterFromRight = query.raycast(ray, 20.0f);
        CHECK(enterFromRight.hit && enterFromRight.t == 0.0f);
        CHECK(enterFromRight.normal.x == 1.0f);

        ray.origin = {8.0f, 16.0f};
        ray.direction = {0.0f, 1.0f};
        CHECK_FALSE(query.raycast(ray, 20.0f).hit);
        ray.direction.y = -1.0f;
        const auto enterFromTop = query.raycast(ray, 20.0f);
        CHECK(enterFromTop.hit && enterFromTop.t == 0.0f);
        CHECK(enterFromTop.normal.y == 1.0f);
    }

    TEST_CASE(AdapterAabbOverlapClipsLargeFiniteBoundsToMap) {
        Tilemap map;
        map.cols = map.rows = 2;
        map.tileWidth = map.tileHeight = 16;
        map.setTile(TileCoord{0, 0}, 7u);
        map.setTile(TileCoord{1, 0}, 7u);
        map.setTile(TileCoord{1, 1}, 7u);
        map.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter query(map);
        const ayt::math::FVector2 min{-3e11f, 0.0f};
        const ayt::math::FVector2 max{3e11f, 16.0f};
        std::vector<TileOverlapHit2D> hits;
        CHECK(query.overlapAabb(min, max).hit);
        CHECK(query.overlapAabbAll(min, max, hits));
        CHECK(hits.size() == 2);
        CHECK(query.overlapAabbAll({32.0f, 0.0f}, max, hits));
        CHECK(hits.empty());
    }

    TEST_CASE(AdapterAabbOverlapFindsFirstMaskedTile) {
        Tilemap map;
        map.cols = 4u;
        map.rows = 4u;
        map.tileWidth = map.tileHeight = 32u;
        map.cellOrigin = {10.0f, 20.0f};
        map.setTile(TileCoord{1, 1}, 7u);
        map.setTile(TileCoord{2, 1}, 8u);
        map.setTile(TileCoord{0, 2}, 8u);
        map.tileCollisionFlags[7u] = CollisionFlags::Hazard;
        map.tileCollisionFlags[8u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter query(map);

        const auto hazard = query.overlapAabb({42.0f, 52.0f},
            {74.0f, 84.0f}, CollisionFlags::Hazard);
        CHECK_TRUE(hazard.hit);
        CHECK_INT_EQ(hazard.cell.x, 1);
        CHECK_INT_EQ(hazard.cell.y, 1);
        CHECK_INT_EQ(hazard.tileId, 7u);
        CHECK_TRUE(hazard.flags == CollisionFlags::Hazard);
        CHECK_FALSE(query.overlapAabb({42.0f, 52.0f},
            {74.0f, 84.0f}, CollisionFlags::Solid).hit);

        const auto solid = query.overlapAabb({42.0f, 52.0f},
            {106.0f, 84.0f}, CollisionFlags::Solid);
        CHECK_TRUE(solid.hit);
        CHECK_INT_EQ(solid.cell.x, 2);
        CHECK_INT_EQ(solid.cell.y, 1);
        CHECK_INT_EQ(solid.tileId, 8u);
        const auto clipped = query.overlapAabb({-20.0f, -20.0f},
            {74.0f, 84.0f}, CollisionFlags::Hazard);
        CHECK_TRUE(clipped.hit);
        CHECK_INT_EQ(clipped.cell.x, 1);
        CHECK_INT_EQ(clipped.cell.y, 1);
        const auto rowOrder = query.overlapAabb({10.0f, 20.0f},
            {106.0f, 116.0f}, CollisionFlags::Solid);
        CHECK_TRUE(rowOrder.hit);
        CHECK_INT_EQ(rowOrder.cell.x, 2);
        CHECK_INT_EQ(rowOrder.cell.y, 1);
    }

    TEST_CASE(AdapterAabbOverlapRejectsInvalidAndEmptyRegions) {
        Tilemap map;
        map.cols = 2u;
        map.rows = 2u;
        map.tileWidth = map.tileHeight = 16u;
        map.setTile(TileCoord{0, 0}, 7u);
        map.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter query(map);
        const float nan = (std::numeric_limits<float>::quiet_NaN)();
        CHECK_FALSE(query.overlapAabb({nan, 0.0f}, {16.0f, 16.0f}).hit);
        CHECK_FALSE(query.overlapAabb({1.0e20f, 0.0f},
            {2.0e20f, 16.0f}).hit);
        CHECK_FALSE(query.overlapAabb({16.0f, 16.0f},
            {16.0f, 32.0f}).hit);
        CHECK_FALSE(query.overlapAabb({32.0f, 0.0f},
            {48.0f, 16.0f}).hit);
        CHECK_FALSE(query.overlapAabb({0.0f, 0.0f},
            {16.0f, 16.0f}, CollisionFlags::Empty).hit);
        map.tileWidth = 0u;
        CHECK_FALSE(query.overlapAabb({0.0f, 0.0f},
            {16.0f, 16.0f}).hit);
        map.tileWidth = 16u;
        map.cellOrigin.x = nan;
        CHECK_FALSE(query.overlapAabb({0.0f, 0.0f},
            {16.0f, 16.0f}).hit);
    }

    TEST_CASE(AdapterRaycastAllOrdersFiltersAndRejectsOverflow) {
        Tilemap map;
        map.cols = 4u;
        map.rows = 1u;
        map.tileWidth = map.tileHeight = 16u;
        map.setTile(TileCoord{1, 0}, 7u);
        map.setTile(TileCoord{2, 0}, 8u);
        map.setTile(TileCoord{3, 0}, 8u);
        map.tileCollisionFlags[7u] = CollisionFlags::Hazard;
        map.tileCollisionFlags[8u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter query(map);
        Ray2D ray;
        ray.origin = {8.0f, 8.0f};
        ray.direction = {2.0f, 0.0f};
        std::vector<RaycastHit2D> hits;

        CHECK_TRUE(query.raycastAll(ray, 20.0f, hits));
        CHECK_INT_EQ(hits.size(), 3u);
        CHECK_TRUE(hits[0].t == 4.0f && hits[0].point.x == 16.0f);
        CHECK_INT_EQ(hits[0].cell.x, 1);
        CHECK_TRUE(hits[1].t == 12.0f && hits[1].point.x == 32.0f);
        CHECK_INT_EQ(hits[1].cell.x, 2);
        CHECK_TRUE(hits[2].t == 20.0f && hits[2].point.x == 48.0f);
        CHECK_INT_EQ(hits[2].cell.x, 3);
        CHECK_TRUE(query.raycastAll(ray, 12.0f, hits));
        CHECK_INT_EQ(hits.size(), 2u);
        CHECK_TRUE(query.raycastAll(ray, 20.0f, hits,
            CollisionFlags::Hazard));
        CHECK_INT_EQ(hits.size(), 1u);
        CHECK_INT_EQ(hits[0].cell.x, 1);
        ray.tMin = 10.0f;
        CHECK_TRUE(query.raycastAll(ray, 20.0f, hits));
        CHECK_INT_EQ(hits.size(), 2u);
        CHECK_INT_EQ(hits[0].cell.x, 2);
        ray.tMin = 0.0f;
        CHECK_TRUE(query.raycastAll(ray, 20.0f, hits,
            CollisionFlags::None));
        CHECK_TRUE(hits.empty());
        CHECK_FALSE(query.raycastAll(ray, 20.0f, hits,
            kAnyCollisionFlags, 2u));
        CHECK_TRUE(hits.empty());
        CHECK_FALSE(query.raycastAll(ray, 20.0f, hits,
            kAnyCollisionFlags, 0u));
        CHECK_TRUE(hits.empty());
        const float nan = (std::numeric_limits<float>::quiet_NaN)();
        ray.origin.x = nan;
        CHECK_FALSE(query.raycastAll(ray, 20.0f, hits));
        CHECK_TRUE(hits.empty());
    }

    TEST_CASE(AdapterRaycastAllStartsAtTrueGridEntry) {
        Tilemap map;
        map.cols = 3u;
        map.rows = 1u;
        map.tileWidth = map.tileHeight = 16u;
        map.setTile(TileCoord{0, 0}, 7u);
        map.setTile(TileCoord{2, 0}, 7u);
        map.tileCollisionFlags[7u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter query(map);
        Ray2D ray;
        ray.origin = {-16.0f, 8.0f};
        ray.direction = {1.0f, 0.0f};
        std::vector<RaycastHit2D> hits;
        CHECK_TRUE(query.raycastAll(ray, 48.0f, hits));
        CHECK_INT_EQ(hits.size(), 2u);
        CHECK_TRUE(hits[0].t == 16.0f);
        CHECK_INT_EQ(hits[0].cell.x, 0);
        CHECK_TRUE(hits[0].normal.x == -1.0f);
        CHECK_TRUE(hits[1].t == 48.0f);
        CHECK_INT_EQ(hits[1].cell.x, 2);
        ray.direction = {-1.0f, 0.0f};
        CHECK_TRUE(query.raycastAll(ray, 48.0f, hits));
        CHECK_TRUE(hits.empty());
    }

    TEST_CASE(AdapterAabbOverlapAllOrdersFiltersAndRejectsOverflow) {
        Tilemap map;
        map.cols = 4u;
        map.rows = 3u;
        map.tileWidth = map.tileHeight = 16u;
        map.setTile(TileCoord{2, 0}, 7u);
        map.setTile(TileCoord{0, 1}, 8u);
        map.setTile(TileCoord{1, 1}, 7u);
        map.tileCollisionFlags[7u] = CollisionFlags::Hazard;
        map.tileCollisionFlags[8u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter query(map);
        std::vector<TileOverlapHit2D> hits;

        CHECK_TRUE(query.overlapAabbAll({0.0f, 0.0f}, {48.0f, 32.0f}, hits));
        CHECK_INT_EQ(hits.size(), 3u);
        CHECK_INT_EQ(hits[0].cell.x, 2);
        CHECK_INT_EQ(hits[0].cell.y, 0);
        CHECK_INT_EQ(hits[1].cell.x, 0);
        CHECK_INT_EQ(hits[1].cell.y, 1);
        CHECK_INT_EQ(hits[1].tileId, 8u);
        CHECK_INT_EQ(hits[2].cell.x, 1);
        CHECK_INT_EQ(hits[2].cell.y, 1);

        CHECK_TRUE(query.overlapAabbAll({-16.0f, -16.0f},
            {48.0f, 32.0f}, hits, CollisionFlags::Hazard));
        CHECK_INT_EQ(hits.size(), 2u);
        CHECK_INT_EQ(hits[0].cell.x, 2);
        CHECK_INT_EQ(hits[1].cell.x, 1);
        CHECK_TRUE(query.overlapAabbAll({0.0f, 0.0f},
            {16.0f, 16.0f}, hits));
        CHECK_TRUE(hits.empty());
        CHECK_TRUE(query.overlapAabbAll({0.0f, 0.0f},
            {48.0f, 32.0f}, hits, CollisionFlags::None));
        CHECK_TRUE(hits.empty());

        CHECK_FALSE(query.overlapAabbAll({0.0f, 0.0f},
            {48.0f, 32.0f}, hits, kAnyCollisionFlags, 2u));
        CHECK_TRUE(hits.empty());
        CHECK_FALSE(query.overlapAabbAll({0.0f, 0.0f},
            {48.0f, 32.0f}, hits, kAnyCollisionFlags, 0u));
        CHECK_TRUE(hits.empty());
        CHECK_FALSE(query.overlapAabbAll({0.0f, 0.0f},
            {48.0f, 32.0f}, hits, kAnyCollisionFlags, 4097u));
        CHECK_TRUE(hits.empty());
        const float nan = (std::numeric_limits<float>::quiet_NaN)();
        CHECK_FALSE(query.overlapAabbAll({nan, 0.0f},
            {48.0f, 32.0f}, hits));
        CHECK_TRUE(hits.empty());
        CHECK_FALSE(query.overlapAabbAll({0.0f, 0.0f},
            {0.0f, 32.0f}, hits));
        CHECK_TRUE(hits.empty());
    }

    TEST_CASE(AdapterAabbSweepFindsEarliestMaskedTile) {
        Tilemap map;
        map.cols = 5u;
        map.rows = 4u;
        map.tileWidth = map.tileHeight = 16u;
        map.cellOrigin = {10.0f, 20.0f};
        map.setTile(TileCoord{1, 1}, 7u);
        map.setTile(TileCoord{2, 1}, 8u);
        map.setTile(TileCoord{1, 2}, 8u);
        map.tileCollisionFlags[7u] = CollisionFlags::Hazard;
        map.tileCollisionFlags[8u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter query(map);

        const auto first = query.sweepAabb({10.0f, 38.0f},
            {20.0f, 48.0f}, {40.0f, 0.0f});
        CHECK_TRUE(first.hit);
        CHECK_TRUE(first.fraction == 0.15f);
        CHECK_INT_EQ(first.cell.x, 1);
        CHECK_INT_EQ(first.cell.y, 1);
        CHECK_INT_EQ(first.tileId, 7u);
        CHECK_TRUE(first.flags == CollisionFlags::Hazard);
        CHECK_TRUE(first.normal.x == -1.0f && first.normal.y == 0.0f);
        CHECK_TRUE(first.center.x == 21.0f && first.center.y == 43.0f);

        const auto solid = query.sweepAabb({10.0f, 38.0f},
            {20.0f, 48.0f}, {40.0f, 0.0f}, CollisionFlags::Solid);
        CHECK_TRUE(solid.hit);
        CHECK_TRUE(solid.fraction == 0.55f);
        CHECK_INT_EQ(solid.cell.x, 2);
        CHECK_INT_EQ(solid.tileId, 8u);
        CHECK_TRUE(solid.normal.x == -1.0f);
        CHECK_FALSE(query.sweepAabb({10.0f, 38.0f},
            {20.0f, 48.0f}, {40.0f, 0.0f}, CollisionFlags::Empty).hit);
    }

    TEST_CASE(AdapterAabbSweepInitialOverlapAndEndpointContact) {
        Tilemap map;
        map.cols = map.rows = 3u;
        map.tileWidth = map.tileHeight = 16u;
        map.setTile(TileCoord{1, 1}, 4u);
        map.tileCollisionFlags[4u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter query(map);

        const auto overlap = query.sweepAabb({17.0f, 17.0f},
            {23.0f, 23.0f}, {0.0f, 0.0f});
        CHECK_TRUE(overlap.hit);
        CHECK_TRUE(overlap.fraction == 0.0f);
        CHECK_TRUE(overlap.normal.x == 0.0f && overlap.normal.y == 0.0f);
        const auto endpoint = query.sweepAabb({0.0f, 17.0f},
            {8.0f, 23.0f}, {8.0f, 0.0f});
        CHECK_TRUE(endpoint.hit);
        CHECK_TRUE(endpoint.fraction == 1.0f);
        CHECK_TRUE(endpoint.normal.x == -1.0f);
        CHECK_FALSE(query.sweepAabb({0.0f, 17.0f},
            {8.0f, 23.0f}, {0.0f, 0.0f}).hit);
        CHECK_FALSE(query.sweepAabb({8.0f, 17.0f},
            {16.0f, 23.0f}, {-8.0f, 0.0f}).hit);
    }

    TEST_CASE(AdapterAabbSweepVerticalTieAndInvalidInputs) {
        Tilemap map;
        map.cols = map.rows = 3u;
        map.tileWidth = map.tileHeight = 16u;
        map.setTile(TileCoord{1, 1}, 4u);
        map.tileCollisionFlags[4u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter query(map);

        const auto vertical = query.sweepAabb({17.0f, 0.0f},
            {23.0f, 8.0f}, {0.0f, 16.0f});
        CHECK_TRUE(vertical.hit);
        CHECK_TRUE(vertical.fraction == 0.5f);
        CHECK_TRUE(vertical.normal.x == 0.0f && vertical.normal.y == -1.0f);
        const auto corner = query.sweepAabb({0.0f, 0.0f},
            {8.0f, 8.0f}, {16.0f, 16.0f});
        CHECK_TRUE(corner.hit);
        CHECK_TRUE(corner.fraction == 0.5f);
        CHECK_TRUE(corner.normal.x == -1.0f && corner.normal.y == 0.0f);

        const float nan = (std::numeric_limits<float>::quiet_NaN)();
        CHECK_FALSE(query.sweepAabb({nan, 0.0f}, {8.0f, 8.0f}, {16.0f, 0.0f}).hit);
        CHECK_FALSE(query.sweepAabb({0.0f, 0.0f}, {0.0f, 8.0f}, {16.0f, 0.0f}).hit);
        CHECK_FALSE(query.sweepAabb({0.0f, 0.0f}, {8.0f, 8.0f}, {nan, 0.0f}).hit);
        CHECK_FALSE(query.sweepAabb({1.0e30f, 0.0f},
            {2.0e30f, 8.0f}, {0.0f, 0.0f}).hit);
        map.cols = static_cast<uint32_t>((std::numeric_limits<int32_t>::max)()) + 1u;
        CHECK_FALSE(query.sweepAabb({0.0f, 0.0f},
            {8.0f, 8.0f}, {16.0f, 16.0f}).hit);
    }

    TEST_CASE(AdapterAabbSweepAllOrdersFiltersAndRejectsOverflow) {
        Tilemap map;
        map.cols = 4u;
        map.rows = 3u;
        map.tileWidth = map.tileHeight = 16u;
        map.setTile(TileCoord{1, 0}, 7u);
        map.setTile(TileCoord{1, 1}, 8u);
        map.setTile(TileCoord{2, 1}, 8u);
        map.tileCollisionFlags[7u] = CollisionFlags::Hazard;
        map.tileCollisionFlags[8u] = CollisionFlags::Solid;
        TilemapCollisionQueryAdapter query(map);
        std::vector<TileSweepHit2D> hits;

        CHECK_TRUE(query.sweepAabbAll({0.0f, 8.0f}, {8.0f, 24.0f},
            {32.0f, 0.0f}, hits));
        CHECK_INT_EQ(hits.size(), 3u);
        CHECK_TRUE(hits[0].fraction == 0.25f);
        CHECK_INT_EQ(hits[0].cell.x, 1);
        CHECK_INT_EQ(hits[0].cell.y, 0);
        CHECK_TRUE(hits[0].normal.x == -1.0f);
        CHECK_TRUE(hits[1].fraction == 0.25f);
        CHECK_INT_EQ(hits[1].cell.y, 1);
        CHECK_TRUE(hits[2].fraction == 0.75f);
        CHECK_INT_EQ(hits[2].cell.x, 2);

        CHECK_TRUE(query.sweepAabbAll({0.0f, 8.0f}, {8.0f, 24.0f},
            {32.0f, 0.0f}, hits, CollisionFlags::Solid));
        CHECK_INT_EQ(hits.size(), 2u);
        CHECK_INT_EQ(hits[0].tileId, 8u);
        CHECK_TRUE(query.sweepAabbAll({0.0f, 8.0f}, {8.0f, 24.0f},
            {8.0f, 0.0f}, hits));
        CHECK_INT_EQ(hits.size(), 2u);
        CHECK_TRUE(hits[0].fraction == 1.0f);
        CHECK_TRUE(query.sweepAabbAll({17.0f, 17.0f}, {23.0f, 23.0f},
            {0.0f, 0.0f}, hits));
        CHECK_INT_EQ(hits.size(), 1u);
        CHECK_TRUE(hits[0].fraction == 0.0f);
        CHECK_TRUE(hits[0].normal.x == 0.0f && hits[0].normal.y == 0.0f);
        CHECK_TRUE(query.sweepAabbAll({0.0f, 8.0f}, {8.0f, 24.0f},
            {32.0f, 0.0f}, hits, CollisionFlags::None));
        CHECK_TRUE(hits.empty());

        CHECK_FALSE(query.sweepAabbAll({0.0f, 8.0f}, {8.0f, 24.0f},
            {32.0f, 0.0f}, hits, kAnyCollisionFlags, 2u));
        CHECK_TRUE(hits.empty());
        CHECK_FALSE(query.sweepAabbAll({0.0f, 8.0f}, {8.0f, 24.0f},
            {32.0f, 0.0f}, hits, kAnyCollisionFlags, 0u));
        CHECK_TRUE(hits.empty());
        CHECK_FALSE(query.sweepAabbAll({0.0f, 8.0f}, {8.0f, 24.0f},
            {32.0f, 0.0f}, hits, kAnyCollisionFlags, 4097u));
        CHECK_TRUE(hits.empty());
        const float nan = (std::numeric_limits<float>::quiet_NaN)();
        CHECK_FALSE(query.sweepAabbAll({nan, 8.0f}, {8.0f, 24.0f},
            {32.0f, 0.0f}, hits));
        CHECK_TRUE(hits.empty());
    }

TEST_SUITE_END

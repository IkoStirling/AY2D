// AYTilemapCollisionAdapter.cpp — Phase 5 concrete adapter body.
//
// design.md §8.1 + §11 Phase 5 row + §13.35 D3 + §13.37 AH-7.
//
// Today the adapter is a thin delegator: `flagsAt` forwards to
// `Tilemap::flagsAtRaw`, which Phase 5 fixes to return
// `CollisionFlags::Empty` for any cell (no per-tile flag
// storage yet; that ships with the cross-module PR to
// AYResource for the `.aytilemap` binary).
//
// `raycast` is an axis-aligned Amanatides-Woo 2D DDA walker
// (D3 / §13.35, OOB entry correction §13.37). The walker is
// geometry-only (no collision resolver per §8.2); the consumer-side
// resolver (broadphase, character controller, normal-based correction) lands via
// the cross-module PR to AYPhysics (§4.2.1).

#include "AY2D/TilemapCollisionAdapter.h"

#include "AY2D/TileCollision.h"
#include "AY2D/TileMath.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <stdexcept>

namespace ayt::ay2d {

namespace {

bool intersectSlab(float origin,
                   float direction,
                   float slabMin,
                   float slabMax,
                   float& tEnter,
                   float& tExit) noexcept {
    if (direction == 0.0f) {
        return origin >= slabMin && origin < slabMax;
    }

    float t0 = (slabMin - origin) / direction;
    float t1 = (slabMax - origin) / direction;
    if (t0 > t1) {
        const float tmp = t0;
        t0 = t1;
        t1 = tmp;
    }
    tEnter = std::fmax(tEnter, t0);
    tExit = std::fmin(tExit, t1);
    return tEnter <= tExit;
}

TileCoord boundedCell(ayt::math::FVector2 point,
                      ayt::math::FVector2 origin,
                      float width, float height,
                      uint32_t cols, uint32_t rows) noexcept {
    const double x = std::floor((static_cast<double>(point.x) - origin.x)
                                / width);
    const double y = std::floor((static_cast<double>(point.y) - origin.y)
                                / height);
    return {
        static_cast<int32_t>(std::clamp(x, 0.0,
            static_cast<double>(cols - 1u))),
        static_cast<int32_t>(std::clamp(y, 0.0,
            static_cast<double>(rows - 1u)))};
}

} // namespace

CollisionFlags TilemapCollisionQueryAdapter::flagsAt(TileCoord cell) const noexcept {
    if (_map == nullptr) return CollisionFlags::Empty;
    // flagsAtRaw currently ignores `cell` and returns the placeholder
    // Empty (post-Phase-5 body fix). The cast `static_cast<CollisionFlags>`
    // is well-defined: the uint32_t payload is one of the
    // CollisionFlags enumerators by construction.
    return static_cast<CollisionFlags>(_map->flagsAtRaw(cell));
}

RaycastHit2D TilemapCollisionQueryAdapter::raycast(Ray2D ray, float maxDistance) const noexcept {
    return raycast(ray, maxDistance, kAnyCollisionFlags);
}

namespace {

template <typename Visitor>
bool visitRaycastCandidates(const Tilemap* map, Ray2D ray,
                            float maxDistance, CollisionFlags mask,
                            Visitor&& visit) {
    // §8.1 + §13.35 — Amanatides-Woo 2D DDA walker (in-AY2D, geometry
    // only; no collision resolver per §8.2). Early-exit predicate =
    // `flagsAtRaw(c) != CollisionFlags::Empty` (L-3D-1).

    // Do not narrow invalid or out-of-range float coordinates to TileCoord.
    if (!std::isfinite(ray.origin.x) || !std::isfinite(ray.origin.y)
        || !std::isfinite(ray.direction.x)
        || !std::isfinite(ray.direction.y)
        || !std::isfinite(ray.tMin) || ray.tMin < 0.0f
        || !std::isfinite(maxDistance) || maxDistance < 0.0f
        || (ray.direction.x == 0.0f && ray.direction.y == 0.0f)) {
        return false;
    }
    if (map == nullptr) return false;
    if (mask == CollisionFlags::None || mask == CollisionFlags::Empty) {
        return true;
    }
    if (ray.tMin > maxDistance) return false;
    if (map->tileWidth == 0u || map->tileHeight == 0u) return false;

    const uint32_t cols = map->cols;
    const uint32_t rows = map->rows;
    if (cols == 0u || rows == 0u
        || cols > static_cast<uint32_t>((std::numeric_limits<int32_t>::max)())
        || rows > static_cast<uint32_t>((std::numeric_limits<int32_t>::max)())) {
        return false;
    }

    const float tileW = static_cast<float>(map->tileWidth);
    const float tileH = static_cast<float>(map->tileHeight);
    const ayt::math::FVector2 cellOrigin = map->cellOrigin;
    if (!std::isfinite(cellOrigin.x) || !std::isfinite(cellOrigin.y))
        return false;

    // L-3D-2: walker normalizes internally for DDA bookkeeping; the
    // returned `hit.t` is along the ORIGINAL `ray.direction` (so
    // `pointAt(t) == origin + t * direction` always holds).
    const float dx = ray.direction.x;
    const float dy = ray.direction.y;
    const float invDx = (dx != 0.0f) ? 1.0f / dx : 0.0f;
    const float invDy = (dy != 0.0f) ? 1.0f / dy : 0.0f;

    // L-3D-4-R1: an OOB origin must enter the grid AABB along the
    // actual ray. Snapping directly to an edge cell could report a
    // hit on a ray that never intersects the grid.
    const float gridMinX = cellOrigin.x;
    const float gridMinY = cellOrigin.y;
    const float gridMaxX = gridMinX + static_cast<float>(cols) * tileW;
    const float gridMaxY = gridMinY + static_cast<float>(rows) * tileH;
    if (!std::isfinite(gridMaxX) || !std::isfinite(gridMaxY)
        || gridMaxX <= gridMinX || gridMaxY <= gridMinY) {
        return false;
    }
    const bool originInside = ray.origin.x >= gridMinX
        && ray.origin.x < gridMaxX && ray.origin.y >= gridMinY
        && ray.origin.y < gridMaxY;
    TileCoord cell{};
    float firstT = ray.tMin;
    ayt::math::FVector2 entryNormal{0.0f, 0.0f};
    if (!originInside) {
        float tEnter = -std::numeric_limits<float>::infinity();
        float tExit = std::numeric_limits<float>::infinity();
        if (!intersectSlab(ray.origin.x, dx, gridMinX, gridMaxX, tEnter, tExit)
            || !intersectSlab(ray.origin.y, dy, gridMinY, gridMaxY, tEnter, tExit)
            || tExit < ray.tMin) {
            return true;
        }

        firstT = std::fmax(tEnter, ray.tMin);
        if (firstT > maxDistance || firstT > tExit) return true;

        if (firstT == tEnter) {
            float enterX = -std::numeric_limits<float>::infinity();
            float enterY = -std::numeric_limits<float>::infinity();
            if (ray.origin.x < gridMinX && dx > 0.0f) {
                enterX = (gridMinX - ray.origin.x) / dx;
            } else if (ray.origin.x > gridMaxX && dx < 0.0f) {
                enterX = (gridMaxX - ray.origin.x) / dx;
            }
            if (ray.origin.y < gridMinY && dy > 0.0f) {
                enterY = (gridMinY - ray.origin.y) / dy;
            } else if (ray.origin.y > gridMaxY && dy < 0.0f) {
                enterY = (gridMaxY - ray.origin.y) / dy;
            }
            if (enterX >= enterY) {
                entryNormal = ayt::math::FVector2{-static_cast<float>(dx > 0.0f ? 1 : -1), 0.0f};
            } else {
                entryNormal = ayt::math::FVector2{0.0f, -static_cast<float>(dy > 0.0f ? 1 : -1)};
            }
        }

        ayt::math::FVector2 entry = ray.pointAt(firstT);
        if (!std::isfinite(entry.x) || !std::isfinite(entry.y))
            return false;
        if (dx != 0.0f) {
            entry.x = std::nextafter(entry.x,
                                     dx > 0.0f
                                         ? std::numeric_limits<float>::infinity()
                                         : -std::numeric_limits<float>::infinity());
        }
        if (dy != 0.0f) {
            entry.y = std::nextafter(entry.y,
                                     dy > 0.0f
                                         ? std::numeric_limits<float>::infinity()
                                         : -std::numeric_limits<float>::infinity());
        }
        cell = boundedCell(entry, cellOrigin, tileW, tileH, cols, rows);
    } else {
        cell = boundedCell(ray.origin, cellOrigin, tileW, tileH, cols, rows);
    }

    const int32_t stepX = (dx > 0.0f) ? 1 : (dx < 0.0f) ? -1 : 0;
    const int32_t stepY = (dy > 0.0f) ? 1 : (dy < 0.0f) ? -1 : 0;

    // World-space center of the *current* cell along each axis
    // (cell CENTER per R-3E.5, AY2D/TileMath.h:18-19). Walker derives
    // edges by `center +/- 0.5 * tileSize * sign`; this is the
    // half-cell trap documented in AY2D/Tilemap.h:203-208.
    auto cellCenterX = [&](TileCoord c) -> float {
        return cellToWorld(c, cellOrigin, tileW, tileH).x;
    };
    auto cellCenterY = [&](TileCoord c) -> float {
        return cellToWorld(c, cellOrigin, tileW, tileH).y;
    };

    const float kInf = std::numeric_limits<float>::infinity();

    // tMaxX/Y = parametric distance (along ORIGINAL `direction`)
    // at which the ray crosses the next X / Y cell boundary from
    // inside the current cell.
    const float tMaxX = (stepX != 0)
        ? (cellCenterX(cell) + 0.5f * tileW * static_cast<float>(stepX) - ray.origin.x) * invDx
        : kInf;
    const float tMaxY = (stepY != 0)
        ? (cellCenterY(cell) + 0.5f * tileH * static_cast<float>(stepY) - ray.origin.y) * invDy
        : kInf;
    const float tDeltaX = (stepX != 0) ? tileW * std::fabs(invDx) : kInf;
    const float tDeltaY = (stepY != 0) ? tileH * std::fabs(invDy) : kInf;

    // L-3D-5: an in-grid origin cell is always tested. An OOB ray
    // starts at its true grid-entry cell. In either case the reported
    // t is monotone and never precedes tMin.
    RaycastHit2D hit{};
    hit.cell  = cell;
    hit.flags = static_cast<CollisionFlags>(map->flagsAtRaw(cell));
    if (hit.flags != CollisionFlags::Empty
        && (hit.flags & mask) != CollisionFlags::None) {
        if (firstT <= maxDistance) {
            hit.hit = true;
            hit.t = firstT;
            hit.point = ray.pointAt(hit.t);
            hit.normal = entryNormal;
        }
        if (hit.hit && !visit(hit)) return true;
    }

    float tNextX = tMaxX;
    float tNextY = tMaxY;
    int32_t curX = cell.x;
    int32_t curY = cell.y;

    // Safety cap: at most cols + rows steps covers any path through
    // the grid (every step crosses at least one cell boundary).
    const int64_t maxSteps = static_cast<int64_t>(cols) + static_cast<int64_t>(rows) + 1;
    for (int64_t step = 0; step < maxSteps; ++step) {
        const float tEntry = std::fmin(tNextX, tNextY);

        // L-3D-6: hard cutoff (inclusive: `t == maxDistance` still
        // reports the hit below).
        if (tEntry > maxDistance) break;

        // L-3D-5: skip cells whose entry t is behind tMin without
        // flag test.
        if (tEntry < ray.tMin) {
            if (tNextX <= tNextY) {
                curX += stepX;
                tNextX += tDeltaX;
            } else {
                curY += stepY;
                tNextY += tDeltaY;
            }
            if (!isCellInWorldBounds(TileCoord{curX, curY}, cols, rows)) break;
            continue;
        }

        // Advance one cell along whichever boundary is nearer.
        const bool xWon = (tNextX <= tNextY);
        if (xWon) {
            curX += stepX;
            tNextX += tDeltaX;
        } else {
            curY += stepY;
            tNextY += tDeltaY;
        }
        const TileCoord next{curX, curY};
        if (!isCellInWorldBounds(next, cols, rows)) break;
        const CollisionFlags f = static_cast<CollisionFlags>(map->flagsAtRaw(next));
        if (f != CollisionFlags::Empty
            && (f & mask) != CollisionFlags::None) {
            hit.hit   = true;
            hit.t     = tEntry;
            hit.cell  = next;
            hit.flags = f;
            hit.point = ray.pointAt(tEntry);
            hit.normal = xWon
                ? ayt::math::FVector2{-static_cast<float>(stepX), 0.0f}
                : ayt::math::FVector2{0.0f, -static_cast<float>(stepY)};
            if (!visit(hit)) return true;
        }
    }
    return true;
}

} // namespace

RaycastHit2D TilemapCollisionQueryAdapter::raycast(
    Ray2D ray, float maxDistance, CollisionFlags mask) const noexcept {
    RaycastHit2D first{};
    (void)visitRaycastCandidates(_map, ray, maxDistance, mask,
        [&first](const RaycastHit2D& hit) noexcept {
            first = hit;
            return false;
        });
    return first;
}

bool TilemapCollisionQueryAdapter::raycastAll(
    Ray2D ray, float maxDistance, std::vector<RaycastHit2D>& out,
    CollisionFlags mask, uint32_t maxHits) const noexcept {
    out.clear();
    if (maxHits == 0u || maxHits > 4096u) return false;
    bool overflow = false;
    try {
        const bool valid = visitRaycastCandidates(_map, ray, maxDistance,
            mask, [&out, maxHits, &overflow](const RaycastHit2D& hit) {
                if (out.size() == maxHits) {
                    overflow = true;
                    return false;
                }
                out.push_back(hit);
                return true;
            });
        if (!valid || overflow) {
            out.clear();
            return false;
        }
        return true;
    } catch (const std::bad_alloc&) {
        out.clear();
        return false;
    } catch (const std::length_error&) {
        out.clear();
        return false;
    }
}

TileOverlapHit2D TilemapCollisionQueryAdapter::overlapAabb(
    ayt::math::FVector2 worldMin,
    ayt::math::FVector2 worldMax,
    CollisionFlags mask) const noexcept {
    if (_map == nullptr || _map->tileWidth == 0u || _map->tileHeight == 0u
        || _map->cols == 0u || _map->rows == 0u
        || _map->cols > static_cast<uint32_t>((std::numeric_limits<int32_t>::max)())
        || _map->rows > static_cast<uint32_t>((std::numeric_limits<int32_t>::max)())
        || !std::isfinite(_map->cellOrigin.x)
        || !std::isfinite(_map->cellOrigin.y)) return {};
    const CollisionFlags activeMask = mask & kAnyCollisionFlags;
    if (activeMask == CollisionFlags::None) return {};
    TileRect cells = aabbOverlappingCells(worldMin, worldMax,
        _map->cellOrigin, static_cast<float>(_map->tileWidth),
        static_cast<float>(_map->tileHeight));
    if (isEmpty(cells)) return {};
    cells = clampToGrid(cells, _map->cols, _map->rows);
    for (int64_t row = cells.y0; row < cells.y1; ++row) {
        for (int64_t col = cells.x0; col < cells.x1; ++col) {
            const TileCoord cell{static_cast<int32_t>(col),
                                 static_cast<int32_t>(row)};
            const CollisionFlags flags = static_cast<CollisionFlags>(
                _map->flagsAtRaw(cell));
            if (flags != CollisionFlags::Empty
                && (flags & activeMask) != CollisionFlags::None) {
                return {true, cell, _map->getTile(cell), flags};
            }
        }
    }
    return {};
}

bool TilemapCollisionQueryAdapter::overlapAabbAll(
    ayt::math::FVector2 worldMin,
    ayt::math::FVector2 worldMax,
    std::vector<TileOverlapHit2D>& out,
    CollisionFlags mask, uint32_t maxHits) const noexcept {
    out.clear();
    if (_map == nullptr || _map->tileWidth == 0u || _map->tileHeight == 0u
        || _map->cols == 0u || _map->rows == 0u
        || _map->cols > static_cast<uint32_t>((std::numeric_limits<int32_t>::max)())
        || _map->rows > static_cast<uint32_t>((std::numeric_limits<int32_t>::max)())
        || !std::isfinite(_map->cellOrigin.x)
        || !std::isfinite(_map->cellOrigin.y)
        || !std::isfinite(worldMin.x) || !std::isfinite(worldMin.y)
        || !std::isfinite(worldMax.x) || !std::isfinite(worldMax.y)
        || worldMax.x <= worldMin.x || worldMax.y <= worldMin.y
        || maxHits == 0u || maxHits > 4096u) return false;
    const CollisionFlags activeMask = mask & kAnyCollisionFlags;
    if (activeMask == CollisionFlags::None) return true;
    TileRect cells = aabbOverlappingCells(worldMin, worldMax,
        _map->cellOrigin, static_cast<float>(_map->tileWidth),
        static_cast<float>(_map->tileHeight));
    if (isEmpty(cells)) return true;
    cells = clampToGrid(cells, _map->cols, _map->rows);
    try {
        for (int64_t row = cells.y0; row < cells.y1; ++row) {
            for (int64_t col = cells.x0; col < cells.x1; ++col) {
                const TileCoord cell{static_cast<int32_t>(col),
                                     static_cast<int32_t>(row)};
                const CollisionFlags flags = static_cast<CollisionFlags>(
                    _map->flagsAtRaw(cell));
                if (flags == CollisionFlags::Empty
                    || (flags & activeMask) == CollisionFlags::None) continue;
                if (out.size() == maxHits) {
                    out.clear();
                    return false;
                }
                out.push_back({true, cell, _map->getTile(cell), flags});
            }
        }
        return true;
    } catch (const std::bad_alloc&) {
        out.clear();
        return false;
    }
}

namespace {

template <typename Visitor>
bool visitAabbSweepCandidates(
    const Tilemap* map,
    ayt::math::FVector2 worldMin,
    ayt::math::FVector2 worldMax,
    ayt::math::FVector2 displacement,
    CollisionFlags mask, Visitor&& visit) {
    if (map == nullptr || map->tileWidth == 0u || map->tileHeight == 0u
        || map->cols == 0u || map->rows == 0u
        || map->cols > static_cast<uint32_t>((std::numeric_limits<int32_t>::max)())
        || map->rows > static_cast<uint32_t>((std::numeric_limits<int32_t>::max)())
        || !std::isfinite(map->cellOrigin.x)
        || !std::isfinite(map->cellOrigin.y)
        || !std::isfinite(worldMin.x) || !std::isfinite(worldMin.y)
        || !std::isfinite(worldMax.x) || !std::isfinite(worldMax.y)
        || !std::isfinite(displacement.x) || !std::isfinite(displacement.y)
        || worldMax.x <= worldMin.x || worldMax.y <= worldMin.y) return false;
    const CollisionFlags activeMask = mask & kAnyCollisionFlags;
    if (activeMask == CollisionFlags::None) return true;

    const double minX = worldMin.x, minY = worldMin.y;
    const double maxX = worldMax.x, maxY = worldMax.y;
    const double dx = displacement.x, dy = displacement.y;
    const double originX = map->cellOrigin.x, originY = map->cellOrigin.y;
    const double width = map->tileWidth, height = map->tileHeight;
    const double gridMaxX = originX + static_cast<double>(map->cols) * width;
    const double gridMaxY = originY + static_cast<double>(map->rows) * height;
    const double broadMinX = (std::min)(minX, minX + dx);
    const double broadMinY = (std::min)(minY, minY + dy);
    const double broadMaxX = (std::max)(maxX, maxX + dx);
    const double broadMaxY = (std::max)(maxY, maxY + dy);
    if (broadMaxX < originX || broadMaxY < originY
        || broadMinX > gridMaxX || broadMinY > gridMaxY) return true;

    // One-cell padding retains exact boundary contact at t=0 or t=1.
    // Clamp in double before narrowing so distant finite inputs stay safe.
    const auto lowCell = [](double bound, double origin, double size,
                            uint32_t count) noexcept -> int32_t {
        const double index = std::floor((bound - origin) / size) - 1.0;
        return static_cast<int32_t>((std::max)(0.0,
            (std::min)(index, static_cast<double>(count - 1u))));
    };
    const auto highCell = [](double bound, double origin, double size,
                             uint32_t count) noexcept -> int32_t {
        const double index = std::floor((bound - origin) / size) + 1.0;
        return static_cast<int32_t>((std::max)(0.0,
            (std::min)(index, static_cast<double>(count - 1u))));
    };
    const int32_t x0 = lowCell(broadMinX, originX, width, map->cols);
    const int32_t x1 = highCell(broadMaxX, originX, width, map->cols);
    const int32_t y0 = lowCell(broadMinY, originY, height, map->rows);
    const int32_t y1 = highCell(broadMaxY, originY, height, map->rows);
    const double infinity = (std::numeric_limits<double>::infinity)();

    for (int64_t row = y0; row <= y1; ++row) {
        for (int64_t col = x0; col <= x1; ++col) {
            const TileCoord cell{static_cast<int32_t>(col),
                                 static_cast<int32_t>(row)};
            const CollisionFlags flags = static_cast<CollisionFlags>(
                map->flagsAtRaw(cell));
            if ((flags & activeMask) == CollisionFlags::None) continue;

            const double tileMinX = originX + static_cast<double>(col) * width;
            const double tileMinY = originY + static_cast<double>(row) * height;
            const double tileMaxX = tileMinX + width;
            const double tileMaxY = tileMinY + height;
            double entryX = -infinity, entryY = -infinity;
            double exitX = infinity, exitY = infinity;
            ayt::math::FVector2 normalX{}, normalY{};

            if (dx > 0.0) {
                entryX = (tileMinX - maxX) / dx;
                exitX = (tileMaxX - minX) / dx;
                normalX = {-1.0f, 0.0f};
            } else if (dx < 0.0) {
                entryX = (tileMaxX - minX) / dx;
                exitX = (tileMinX - maxX) / dx;
                normalX = {1.0f, 0.0f};
            } else if (maxX <= tileMinX || minX >= tileMaxX) {
                continue;
            }
            if (dy > 0.0) {
                entryY = (tileMinY - maxY) / dy;
                exitY = (tileMaxY - minY) / dy;
                normalY = {0.0f, -1.0f};
            } else if (dy < 0.0) {
                entryY = (tileMaxY - minY) / dy;
                exitY = (tileMinY - maxY) / dy;
                normalY = {0.0f, 1.0f};
            } else if (maxY <= tileMinY || minY >= tileMaxY) {
                continue;
            }

            const bool initialOverlap = minX < tileMaxX && maxX > tileMinX
                && minY < tileMaxY && maxY > tileMinY;
            const double entry = (std::max)(entryX, entryY);
            const double exit = (std::min)(exitX, exitY);
            const double t = initialOverlap ? 0.0 : entry;
            if (!initialOverlap && (t < 0.0 || t > 1.0 || t > exit || exit < 0.0))
                continue;
            const double centerX = (minX + maxX) * 0.5 + dx * t;
            const double centerY = (minY + maxY) * 0.5 + dy * t;
            if (std::fabs(centerX) > (std::numeric_limits<float>::max)()
                || std::fabs(centerY) > (std::numeric_limits<float>::max)()) continue;
            TileSweepHit2D hit;
            hit.hit = true;
            hit.fraction = static_cast<float>(t);
            hit.cell = cell;
            hit.tileId = map->getTile(cell);
            hit.flags = flags;
            hit.center = {static_cast<float>(centerX), static_cast<float>(centerY)};
            hit.normal = initialOverlap ? ayt::math::FVector2{}
                : (entryX >= entryY ? normalX : normalY);
            if (!visit(hit)) return true;
        }
    }
    return true;
}

} // namespace

TileSweepHit2D TilemapCollisionQueryAdapter::sweepAabb(
    ayt::math::FVector2 worldMin,
    ayt::math::FVector2 worldMax,
    ayt::math::FVector2 displacement,
    CollisionFlags mask) const noexcept {
    TileSweepHit2D best{};
    (void)visitAabbSweepCandidates(_map, worldMin, worldMax, displacement,
        mask, [&best](const TileSweepHit2D& hit) noexcept {
            if (!best.hit || hit.fraction < best.fraction) best = hit;
            return true;
        });
    return best;
}

bool TilemapCollisionQueryAdapter::sweepAabbAll(
    ayt::math::FVector2 worldMin,
    ayt::math::FVector2 worldMax,
    ayt::math::FVector2 displacement,
    std::vector<TileSweepHit2D>& out,
    CollisionFlags mask, uint32_t maxHits) const noexcept {
    out.clear();
    if (maxHits == 0u || maxHits > 4096u) return false;
    bool overflow = false;
    try {
        const bool valid = visitAabbSweepCandidates(_map, worldMin, worldMax,
            displacement, mask,
            [&out, maxHits, &overflow](const TileSweepHit2D& hit) {
                if (out.size() == maxHits) {
                    overflow = true;
                    return false;
                }
                out.push_back(hit);
                return true;
            });
        if (!valid || overflow) {
            out.clear();
            return false;
        }
        std::sort(out.begin(), out.end(),
            [](const TileSweepHit2D& a, const TileSweepHit2D& b) noexcept {
                if (a.fraction != b.fraction) return a.fraction < b.fraction;
                if (a.cell.y != b.cell.y) return a.cell.y < b.cell.y;
                return a.cell.x < b.cell.x;
            });
        return true;
    } catch (const std::bad_alloc&) {
        out.clear();
        return false;
    } catch (const std::length_error&) {
        out.clear();
        return false;
    }
}

} // namespace ayt::ay2d

#include "AY2D/DeterministicGrid2D.h"

#include <algorithm>
#include <limits>

namespace ayt::ay2d {

namespace {

int64_t floorDiv(int64_t numerator, int64_t positiveDenominator) noexcept {
    int64_t quotient = numerator / positiveDenominator;
    const int64_t remainder = numerator % positiveDenominator;
    if (remainder < 0) --quotient;
    return quotient;
}

int32_t clampRaw(int64_t raw) noexcept {
    return static_cast<int32_t>(std::clamp(
        raw,
        static_cast<int64_t>(ayt::math::Fixed32::kMinRaw),
        static_cast<int64_t>(ayt::math::Fixed32::kMaxRaw)));
}

int32_t clampCell(int64_t cell) noexcept {
    return static_cast<int32_t>(std::clamp(
        cell,
        static_cast<int64_t>(std::numeric_limits<int32_t>::min()),
        static_cast<int64_t>(std::numeric_limits<int32_t>::max())));
}

} // namespace

DeterministicGrid2D::DeterministicGrid2D(
    const ITileCollisionQuery& query,
    ayt::math::FixedVec2 cellOrigin,
    ayt::math::FixedVec2 cellSize) noexcept
    : _query(&query), _cellOrigin(cellOrigin), _cellSize(cellSize),
      _valid(cellSize.x.raw() > 0 && cellSize.y.raw() > 0) {}

bool DeterministicGrid2D::blocks(int64_t x, int64_t y) const noexcept {
    const CollisionFlags flags = _query->flagsAt(
        TileCoord{clampCell(x), clampCell(y)});
    return (flags & CollisionFlags::Solid) != CollisionFlags::None;
}

FixedAabbMoveResult DeterministicGrid2D::moveAabb(
    ayt::math::FixedVec2 position,
    ayt::math::FixedVec2 halfExtents,
    ayt::math::FixedVec2 delta) const noexcept {
    using ayt::math::Fixed32;
    FixedAabbMoveResult result{};
    result.position = position;
    result.valid = _valid && halfExtents.x.raw() >= 0
        && halfExtents.y.raw() >= 0;
    if (!result.valid) return result;

    const int64_t originX = _cellOrigin.x.raw();
    const int64_t originY = _cellOrigin.y.raw();
    const int64_t sizeX = _cellSize.x.raw();
    const int64_t sizeY = _cellSize.y.raw();
    const int64_t halfX = halfExtents.x.raw();
    const int64_t halfY = halfExtents.y.raw();

    int64_t resolvedX = static_cast<int64_t>((position.x + delta.x).raw());
    const int64_t currentX = position.x.raw();
    const int64_t yMin = floorDiv(static_cast<int64_t>(position.y.raw()) - halfY
                                      - originY,
                                  sizeY);
    // A zero-width interval represents a point. On a cell edge, the
    // fixed coordinate belongs to the cell on the increasing side.
    const int64_t yMax = halfY == 0 ? yMin : floorDiv(static_cast<int64_t>(position.y.raw()) + halfY
                                      - originY - 1,
                                  sizeY);

    if (delta.x.raw() > 0) {
        const int64_t currentLast = floorDiv(currentX + halfX - originX - 1, sizeX);
        const int64_t desiredLast = floorDiv(resolvedX + halfX - originX - 1, sizeX);
        for (int64_t x = currentLast + 1; x <= desiredLast && !result.hitX; ++x) {
            for (int64_t y = yMin; y <= yMax; ++y) {
                if (blocks(x, y)) {
                    resolvedX = originX + x * sizeX - halfX;
                    result.hitX = true;
                    break;
                }
            }
        }
    } else if (delta.x.raw() < 0) {
        const int64_t currentFirst = floorDiv(currentX - halfX - originX, sizeX);
        const int64_t desiredFirst = floorDiv(resolvedX - halfX - originX, sizeX);
        for (int64_t x = currentFirst - 1; x >= desiredFirst && !result.hitX; --x) {
            for (int64_t y = yMin; y <= yMax; ++y) {
                if (blocks(x, y)) {
                    resolvedX = originX + (x + 1) * sizeX + halfX;
                    result.hitX = true;
                    break;
                }
            }
        }
    }
    result.position.x = Fixed32::fromRaw(clampRaw(resolvedX));

    int64_t resolvedY = static_cast<int64_t>((position.y + delta.y).raw());
    const int64_t currentY = position.y.raw();
    const int64_t xMin = floorDiv(resolvedX - halfX - originX, sizeX);
    const int64_t xMax = halfX == 0 ? xMin : floorDiv(resolvedX + halfX - originX - 1, sizeX);

    if (delta.y.raw() > 0) {
        const int64_t currentLast = floorDiv(currentY + halfY - originY - 1, sizeY);
        const int64_t desiredLast = floorDiv(resolvedY + halfY - originY - 1, sizeY);
        for (int64_t y = currentLast + 1; y <= desiredLast && !result.hitY; ++y) {
            for (int64_t x = xMin; x <= xMax; ++x) {
                if (blocks(x, y)) {
                    resolvedY = originY + y * sizeY - halfY;
                    result.hitY = true;
                    break;
                }
            }
        }
    } else if (delta.y.raw() < 0) {
        const int64_t currentFirst = floorDiv(currentY - halfY - originY, sizeY);
        const int64_t desiredFirst = floorDiv(resolvedY - halfY - originY, sizeY);
        for (int64_t y = currentFirst - 1; y >= desiredFirst && !result.hitY; --y) {
            for (int64_t x = xMin; x <= xMax; ++x) {
                if (blocks(x, y)) {
                    resolvedY = originY + (y + 1) * sizeY + halfY;
                    result.hitY = true;
                    break;
                }
            }
        }
    }
    result.position.y = Fixed32::fromRaw(clampRaw(resolvedY));
    result.appliedDelta = {
        result.position.x - position.x,
        result.position.y - position.y,
    };
    return result;
}

} // namespace ayt::ay2d

#pragma once

#include "AY2D/TileWalkGrid2D.h"

#include <span>
#include <vector>

namespace ayt::ay2d {

struct TileWalkWorldAabb2D {
    ayt::math::FVector2 min{};
    ayt::math::FVector2 max{};
};

/// Convert up to 256 half-open world AABBs into sorted unique, grid-clipped
/// temporary blocker cells for TileWalkGrid2D queries. Touching a tile only
/// at its boundary does not block it. Empty off-map boxes contribute nothing.
/// A valid map has positive tile dimensions and at most 1,048,576 cells.
/// At most 4096 unique cells are published; any failure preserves out.
[[nodiscard]] TileWalkStatus2D rasterizeTileWalkWorldBlockers2D(
    const Tilemap& map, std::span<const TileWalkWorldAabb2D> boxes,
    std::vector<TileCoord>& out) noexcept;

} // namespace ayt::ay2d

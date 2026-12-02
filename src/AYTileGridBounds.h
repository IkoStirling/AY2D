#pragma once

#include "AY2D/Tilemap.h"

#include <algorithm>
#include <cmath>

namespace ayt::ay2d::detail {

// The callers validate the finite map, including its int32 cell extents.
inline TileRect overlappingCellsInGrid(const Tilemap& map,
    ayt::math::FVector2 worldMin, ayt::math::FVector2 worldMax) noexcept {
    if (!std::isfinite(worldMin.x) || !std::isfinite(worldMin.y)
        || !std::isfinite(worldMax.x) || !std::isfinite(worldMax.y)
        || worldMin.x >= worldMax.x || worldMin.y >= worldMax.y) {
        return {};
    }

    const double minCol = (double(worldMin.x) - map.cellOrigin.x) / map.tileWidth;
    const double maxCol = (double(worldMax.x) - map.cellOrigin.x) / map.tileWidth;
    const double minRow = (double(worldMin.y) - map.cellOrigin.y) / map.tileHeight;
    const double maxRow = (double(worldMax.y) - map.cellOrigin.y) / map.tileHeight;
    const auto bounded = [](double bound, std::uint32_t count) {
        return static_cast<std::int32_t>(std::clamp(bound, 0.0, double(count)));
    };
    return {bounded(std::floor(minCol), map.cols), bounded(std::floor(minRow), map.rows),
            bounded(std::ceil(maxCol), map.cols), bounded(std::ceil(maxRow), map.rows)};
}

} // namespace ayt::ay2d::detail

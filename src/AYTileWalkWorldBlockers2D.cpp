#include "AY2D/TileWalkWorldBlockers2D.h"

#include "AY2D/TileMath.h"

#include <algorithm>
#include <cmath>
#include <new>

namespace ayt::ay2d {

TileWalkStatus2D rasterizeTileWalkWorldBlockers2D(
    const Tilemap& map, std::span<const TileWalkWorldAabb2D> boxes,
    std::vector<TileCoord>& out) noexcept {
    const auto count = static_cast<std::uint64_t>(map.cols) * map.rows;
    if (!map.cols || !map.rows || count > TileWalkGrid2D::kMaxCells
        || !map.tileWidth || !map.tileHeight || boxes.size() > 256
        || !std::isfinite(map.cellOrigin.x) || !std::isfinite(map.cellOrigin.y))
        return TileWalkStatus2D::Invalid;
    try {
        std::vector<std::uint8_t> marked(static_cast<std::size_t>(count));
        std::vector<TileCoord> cells;
        cells.reserve(256);
        for (const auto& box : boxes) {
            if (!std::isfinite(box.min.x) || !std::isfinite(box.min.y)
                || !std::isfinite(box.max.x) || !std::isfinite(box.max.y)
                || box.max.x <= box.min.x || box.max.y <= box.min.y)
                return TileWalkStatus2D::Invalid;
            const auto rect = clampToGrid(aabbOverlappingCells(
                box.min, box.max, map.cellOrigin,
                static_cast<float>(map.tileWidth),
                static_cast<float>(map.tileHeight)), map.cols, map.rows);
            for (auto y = rect.y0; y < rect.y1; ++y)
                for (auto x = rect.x0; x < rect.x1; ++x) {
                    const auto index = static_cast<std::size_t>(y) * map.cols
                        + static_cast<std::uint32_t>(x);
                    if (marked[index]) continue;
                    if (cells.size() == 4096) return TileWalkStatus2D::Capacity;
                    marked[index] = 1;
                    cells.push_back({x, y});
                }
        }
        std::sort(cells.begin(), cells.end(), [](TileCoord a, TileCoord b) {
            return a.y == b.y ? a.x < b.x : a.y < b.y;
        });
        out.swap(cells);
        return TileWalkStatus2D::Ok;
    } catch (const std::bad_alloc&) {
        return TileWalkStatus2D::Capacity;
    }
}

} // namespace ayt::ay2d

#include <AY2D/ActionTileBlockers2D.h>

#include <algorithm>
#include <cmath>
#include <set>

namespace ayt::ay2d {

bool collectActionTileBlockers2D(
    const ActionRuntime2D& runtime, std::uint64_t tick,
    const ActionInput2D& input,
    const std::vector<ActionPathPoint2D>& ownerPath,
    const TilemapCollisionQueryAdapter& tiles,
    std::vector<ActionBox2D>& out, CollisionFlags mask) {
    if (ownerPath.size() < 2 || ownerPath.size() > 33
        || ownerPath.front().t != 0.0f || ownerPath.back().t != 1.0f
        || !tiles.tilemap()) return false;
    float previous = -1.0f;
    for (const auto& point : ownerPath) {
        if (!std::isfinite(point.t) || point.t <= previous
            || !std::isfinite(point.position.x)
            || !std::isfinite(point.position.y)) return false;
        previous = point.t;
    }
    const auto& final = ownerPath.back().position;
    ActionStep2D preview;
    if (!runtime.previewStep(tick, input, final.x, final.y, preview))
        return false;
    std::vector<ActionBox2D> blockers;
    if (preview.worldHitBoxes.empty()) {
        out.swap(blockers);
        return true;
    }
    std::set<std::pair<std::int32_t, std::int32_t>> cells;
    std::vector<TileSweepHit2D> hits;
    for (const auto& box : preview.worldHitBoxes) {
        for (std::size_t pi = 1; pi < ownerPath.size(); ++pi) {
            const auto& start = ownerPath[pi - 1].position;
            const auto& end = ownerPath[pi].position;
            const double shiftX = static_cast<double>(start.x) - final.x;
            const double shiftY = static_cast<double>(start.y) - final.y;
            const ActionBox2D atStart{
                static_cast<float>(static_cast<double>(box.minX) + shiftX),
                static_cast<float>(static_cast<double>(box.minY) + shiftY),
                static_cast<float>(static_cast<double>(box.maxX) + shiftX),
                static_cast<float>(static_cast<double>(box.maxY) + shiftY)};
            const float dx = static_cast<float>(static_cast<double>(end.x) - start.x);
            const float dy = static_cast<float>(static_cast<double>(end.y) - start.y);
            if (!std::isfinite(atStart.minX) || !std::isfinite(atStart.minY)
                || !std::isfinite(atStart.maxX) || !std::isfinite(atStart.maxY)
                || atStart.minX >= atStart.maxX
                || atStart.minY >= atStart.maxY
                || !std::isfinite(dx) || !std::isfinite(dy)) return false;
            if (!tiles.sweepAabbAll({atStart.minX, atStart.minY},
                                    {atStart.maxX, atStart.maxY}, {dx, dy},
                                    hits, mask, 256)) return false;
            for (const auto& hit : hits) {
                cells.emplace(hit.cell.y, hit.cell.x);
                if (cells.size() > 256) return false;
            }
        }
    }
    blockers.reserve(cells.size());
    for (const auto& [y, x] : cells) {
        const auto cell = tiles.tilemap()->aabbOfCell({x, y});
        const ActionBox2D box{cell.minX, cell.minY, cell.maxX, cell.maxY};
        if (!std::isfinite(box.minX) || !std::isfinite(box.minY)
            || !std::isfinite(box.maxX) || !std::isfinite(box.maxY)
            || box.minX >= box.maxX || box.minY >= box.maxY)
            return false;
        blockers.push_back(box);
    }
    out.swap(blockers);
    return true;
}

} // namespace ayt::ay2d

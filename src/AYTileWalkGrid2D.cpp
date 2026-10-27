#include "AY2D/TileWalkGrid2D.h"

#include "AY2D/TilemapCollisionAdapter.h"

#include <algorithm>
#include <limits>
#include <new>

namespace ayt::ay2d {
namespace {
bool blocks(CollisionFlags flags, CollisionFlags mask) noexcept {
    return (flags & mask) != CollisionFlags::None;
}

bool validSize(const TileEditJournal2D& journal) noexcept {
    const auto count = static_cast<std::uint64_t>(journal.cols()) * journal.rows();
    return journal.cols() && journal.rows() && count <= TileWalkGrid2D::kMaxCells
        && journal.cols() <= static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max())
        && journal.rows() <= static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
}
} // namespace

TileWalkStatus2D TileWalkGrid2D::build(const TileEditJournal2D& journal,
    CollisionFlags blockerMask) noexcept {
    if (!validSize(journal) || blockerMask == CollisionFlags::None
        || (blockerMask & ~kAnyCollisionFlags) != CollisionFlags::None)
        return TileWalkStatus2D::Invalid;
    try {
        if (journal.changesSince(journal.token()).status == TileEditStatus2D::ExternalMutation)
            return TileWalkStatus2D::ExternalMutation;
        const auto count = static_cast<std::size_t>(journal.cols()) * journal.rows();
        std::vector<std::uint8_t> candidate(count);
        TilemapCollisionQueryAdapter query(journal.tilemap());
        for (std::uint32_t y = 0; y < journal.rows(); ++y)
            for (std::uint32_t x = 0; x < journal.cols(); ++x)
                candidate[static_cast<std::size_t>(y) * journal.cols() + x] =
                    blocks(query.flagsAt({static_cast<std::int32_t>(x),
                        static_cast<std::int32_t>(y)}), blockerMask);
        _blocked.swap(candidate);
        _journal = &journal;
        _token = journal.token();
        _mask = blockerMask;
        _cols = journal.cols();
        _rows = journal.rows();
        return TileWalkStatus2D::Ok;
    } catch (const std::bad_alloc&) {
        return TileWalkStatus2D::Capacity;
    }
}

TileWalkStatus2D TileWalkGrid2D::sync(const TileEditJournal2D& journal) noexcept {
    if (_journal != &journal) return TileWalkStatus2D::Invalid;
    try {
        const auto changes = journal.changesSince(_token);
        if (changes.status == TileEditStatus2D::ExternalMutation)
            return TileWalkStatus2D::ExternalMutation;
        if (changes.status == TileEditStatus2D::FullRefresh
            || journal.cols() != _cols || journal.rows() != _rows)
            return build(journal, _mask);
        if (changes.status != TileEditStatus2D::Ok)
            return TileWalkStatus2D::Invalid;
        TilemapCollisionQueryAdapter query(journal.tilemap());
        for (const auto chunk : changes.chunks) {
            const auto x0 = static_cast<std::uint32_t>(chunk.x) * TileEditJournal2D::kChunkWidth;
            const auto y0 = static_cast<std::uint32_t>(chunk.y) * TileEditJournal2D::kChunkWidth;
            if (chunk.x < 0 || chunk.y < 0 || x0 >= _cols || y0 >= _rows)
                return TileWalkStatus2D::Invalid;
        }
        for (const auto chunk : changes.chunks) {
            const auto x0 = static_cast<std::uint32_t>(chunk.x) * TileEditJournal2D::kChunkWidth;
            const auto y0 = static_cast<std::uint32_t>(chunk.y) * TileEditJournal2D::kChunkWidth;
            for (auto y = y0; y < std::min(y0 + TileEditJournal2D::kChunkWidth, _rows); ++y)
                for (auto x = x0; x < std::min(x0 + TileEditJournal2D::kChunkWidth, _cols); ++x)
                    _blocked[static_cast<std::size_t>(y) * _cols + x] =
                        blocks(query.flagsAt({static_cast<std::int32_t>(x),
                            static_cast<std::int32_t>(y)}), _mask);
        }
        _token = changes.current;
        return TileWalkStatus2D::Ok;
    } catch (const std::bad_alloc&) {
        return TileWalkStatus2D::Capacity;
    }
}

TileWalkStatus2D TileWalkGrid2D::findPath(const TileEditJournal2D& journal,
    TileCoord start, TileCoord goal, std::size_t maxVisited,
    std::vector<TileCoord>& out) const noexcept {
    if (_journal != &journal || !maxVisited || maxVisited > kMaxCells)
        return TileWalkStatus2D::Invalid;
    const auto inside = [&](TileCoord c) noexcept {
        return c.x >= 0 && c.y >= 0 && static_cast<std::uint32_t>(c.x) < _cols
            && static_cast<std::uint32_t>(c.y) < _rows;
    };
    if (!inside(start) || !inside(goal)) return TileWalkStatus2D::Invalid;
    const auto index = [&](TileCoord c) noexcept {
        return static_cast<std::size_t>(c.y) * _cols + static_cast<std::uint32_t>(c.x);
    };
    try {
        const auto changes = journal.changesSince(_token);
        if (changes.status == TileEditStatus2D::ExternalMutation)
            return TileWalkStatus2D::ExternalMutation;
        if (changes.status != TileEditStatus2D::Ok || changes.current != _token
            || journal.cols() != _cols || journal.rows() != _rows)
            return TileWalkStatus2D::Stale;
        const auto first = index(start), last = index(goal);
        if (_blocked[first] || _blocked[last]) return TileWalkStatus2D::NoPath;
        std::vector<std::int32_t> parent(_blocked.size(), -1);
        std::vector<std::uint32_t> queue;
        queue.reserve(std::min(maxVisited, _blocked.size()));
        parent[first] = static_cast<std::int32_t>(first);
        queue.push_back(static_cast<std::uint32_t>(first));
        std::size_t cursor = 0;
        while (cursor < queue.size() && cursor < maxVisited) {
            const auto current = queue[cursor++];
            if (current == last) {
                std::vector<TileCoord> route;
                for (auto i = current;; i = static_cast<std::uint32_t>(parent[i])) {
                    route.push_back({static_cast<std::int32_t>(i % _cols),
                        static_cast<std::int32_t>(i / _cols)});
                    if (i == first) break;
                }
                std::reverse(route.begin(), route.end());
                out.swap(route);
                return TileWalkStatus2D::Ok;
            }
            const auto x = current % _cols, y = current / _cols;
            const auto visit = [&](std::size_t next) {
                if (!_blocked[next] && parent[next] < 0) {
                    parent[next] = static_cast<std::int32_t>(current);
                    queue.push_back(static_cast<std::uint32_t>(next));
                }
            };
            if (x) visit(current - 1);
            if (y) visit(current - _cols);
            if (x + 1 < _cols) visit(current + 1);
            if (y + 1 < _rows) visit(current + _cols);
        }
        return queue.size() > maxVisited ? TileWalkStatus2D::BudgetExceeded
            : TileWalkStatus2D::NoPath;
    } catch (const std::bad_alloc&) {
        return TileWalkStatus2D::Capacity;
    }
}

} // namespace ayt::ay2d

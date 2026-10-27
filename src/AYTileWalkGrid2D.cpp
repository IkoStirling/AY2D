#include "AY2D/TileWalkGrid2D.h"

#include "AY2D/TilemapCollisionAdapter.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <queue>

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

TileWalkStatus2D TileWalkGrid2D::currentStatus(
    const TileEditJournal2D& journal) const {
    if (_journal != &journal) return TileWalkStatus2D::Invalid;
    const auto changes = journal.changesSince(_token);
    if (changes.status == TileEditStatus2D::ExternalMutation)
        return TileWalkStatus2D::ExternalMutation;
    return changes.status == TileEditStatus2D::Ok && changes.current == _token
        && journal.cols() == _cols && journal.rows() == _rows
        ? TileWalkStatus2D::Ok : TileWalkStatus2D::Stale;
}

TileWalkStatus2D TileWalkGrid2D::route(
    const std::vector<std::uint8_t>& blocked,
    std::uint32_t cols, std::uint32_t rows, TileCoord start, TileCoord goal,
    std::size_t maxVisited, std::vector<TileCoord>& out) {
    const auto inside = [&](TileCoord c) noexcept {
        return c.x >= 0 && c.y >= 0 && static_cast<std::uint32_t>(c.x) < cols
            && static_cast<std::uint32_t>(c.y) < rows;
    };
    if (!inside(start) || !inside(goal)) return TileWalkStatus2D::Invalid;
    const auto index = [&](TileCoord c) noexcept {
        return static_cast<std::size_t>(c.y) * cols + static_cast<std::uint32_t>(c.x);
    };
    const auto first = index(start), last = index(goal);
    if (blocked[first] || blocked[last]) return TileWalkStatus2D::NoPath;
    std::vector<std::int32_t> parent(blocked.size(), -1);
    std::vector<std::uint32_t> queue;
    queue.reserve(std::min(maxVisited, blocked.size()));
    parent[first] = static_cast<std::int32_t>(first);
    queue.push_back(static_cast<std::uint32_t>(first));
    std::size_t cursor = 0;
    while (cursor < queue.size() && cursor < maxVisited) {
        const auto current = queue[cursor++];
        if (current == last) {
            std::vector<TileCoord> result;
            for (auto i = current;; i = static_cast<std::uint32_t>(parent[i])) {
                result.push_back({static_cast<std::int32_t>(i % cols),
                    static_cast<std::int32_t>(i / cols)});
                if (i == first) break;
            }
            std::reverse(result.begin(), result.end());
            out.swap(result);
            return TileWalkStatus2D::Ok;
        }
        const auto x = current % cols, y = current / cols;
        const auto visit = [&](std::size_t next) {
            if (!blocked[next] && parent[next] < 0) {
                parent[next] = static_cast<std::int32_t>(current);
                queue.push_back(static_cast<std::uint32_t>(next));
            }
        };
        if (x) visit(current - 1);
        if (y) visit(current - cols);
        if (x + 1 < cols) visit(current + 1);
        if (y + 1 < rows) visit(current + cols);
    }
    return queue.size() > maxVisited ? TileWalkStatus2D::BudgetExceeded
        : TileWalkStatus2D::NoPath;
}

TileWalkStatus2D TileWalkGrid2D::findPath(const TileEditJournal2D& journal,
    TileCoord start, TileCoord goal, std::size_t maxVisited,
    std::vector<TileCoord>& out) const noexcept {
    if (!maxVisited || maxVisited > kMaxCells) return TileWalkStatus2D::Invalid;
    try {
        const auto status = currentStatus(journal);
        if (status != TileWalkStatus2D::Ok) return status;
        return route(_blocked, _cols, _rows, start, goal, maxVisited, out);
    } catch (const std::bad_alloc&) {
        return TileWalkStatus2D::Capacity;
    }
}

TileWalkStatus2D TileWalkGrid2D::findPathForFootprint(
    const TileEditJournal2D& journal, TileCoord start, TileCoord goal,
    TileWalkFootprint2D footprint, std::span<const TileCoord> temporaryBlocked,
    std::size_t maxVisited, std::vector<TileCoord>& out) const noexcept {
    if (!footprint.width || !footprint.height || footprint.width > 16
        || footprint.height > 16 || temporaryBlocked.size() > 4096
        || !maxVisited || maxVisited > kMaxCells)
        return TileWalkStatus2D::Invalid;
    if (footprint.width == 1 && footprint.height == 1 && temporaryBlocked.empty())
        return findPath(journal, start, goal, maxVisited, out);
    try {
        const auto status = currentStatus(journal);
        if (status != TileWalkStatus2D::Ok) return status;
        std::vector<std::uint8_t> occupied = _blocked;
        for (const auto cell : temporaryBlocked) {
            if (cell.x < 0 || cell.y < 0
                || static_cast<std::uint32_t>(cell.x) >= _cols
                || static_cast<std::uint32_t>(cell.y) >= _rows)
                return TileWalkStatus2D::Invalid;
            occupied[static_cast<std::size_t>(cell.y) * _cols
                + static_cast<std::uint32_t>(cell.x)] = 1;
        }
        const auto stride = static_cast<std::size_t>(_cols) + 1;
        std::vector<std::uint32_t> prefix(stride * (static_cast<std::size_t>(_rows) + 1));
        for (std::uint32_t y = 0; y < _rows; ++y) {
            std::uint32_t row = 0;
            for (std::uint32_t x = 0; x < _cols; ++x) {
                row += occupied[static_cast<std::size_t>(y) * _cols + x];
                prefix[(static_cast<std::size_t>(y) + 1) * stride + x + 1] =
                    prefix[static_cast<std::size_t>(y) * stride + x + 1] + row;
            }
        }
        std::vector<std::uint8_t> anchorBlocked(_blocked.size(), 1);
        for (std::uint32_t y = 0; y + footprint.height <= _rows; ++y)
            for (std::uint32_t x = 0; x + footprint.width <= _cols; ++x) {
                const auto right = x + footprint.width, bottom = y + footprint.height;
                const auto total = prefix[static_cast<std::size_t>(bottom) * stride + right]
                    - prefix[static_cast<std::size_t>(y) * stride + right]
                    - prefix[static_cast<std::size_t>(bottom) * stride + x]
                    + prefix[static_cast<std::size_t>(y) * stride + x];
                anchorBlocked[static_cast<std::size_t>(y) * _cols + x] = total != 0;
            }
        return route(anchorBlocked, _cols, _rows, start, goal, maxVisited, out);
    } catch (const std::bad_alloc&) {
        return TileWalkStatus2D::Capacity;
    }
}

TileWalkStatus2D TileWalkGrid2D::planPathForFootprint(
    const TileEditJournal2D& journal, TileCoord start, TileCoord goal,
    TileWalkFootprint2D footprint, std::span<const TileCoord> temporaryBlocked,
    std::size_t maxVisited, TileWalkPlan2D& out) const noexcept {
    std::vector<TileCoord> candidate;
    const auto status = findPathForFootprint(journal, start, goal, footprint,
        temporaryBlocked, maxVisited, candidate);
    if (status != TileWalkStatus2D::Ok) return status;
    if (candidate.size() > kMaxPlanCells) return TileWalkStatus2D::Capacity;
    out.cells.swap(candidate);
    out.token = _token;
    out.footprint = footprint;
    return TileWalkStatus2D::Ok;
}

TileWalkStatus2D TileWalkGrid2D::validateRemainingPath(
    const TileEditJournal2D& journal, const TileWalkPlan2D& plan,
    std::size_t fromWaypoint, std::span<const TileCoord> temporaryBlocked,
    TileEditToken2D& validatedToken) const noexcept {
    if (plan.cells.empty() || plan.cells.size() > kMaxPlanCells
        || fromWaypoint >= plan.cells.size() || !plan.footprint.width
        || !plan.footprint.height || plan.footprint.width > 16
        || plan.footprint.height > 16 || temporaryBlocked.size() > 4096)
        return TileWalkStatus2D::Invalid;
    try {
        const auto status = currentStatus(journal);
        if (status != TileWalkStatus2D::Ok) return status;
        if (plan.token.generation != _token.generation
            || plan.token.revision > _token.revision)
            return TileWalkStatus2D::Stale;
        std::vector<std::uint8_t> occupied = _blocked;
        for (const auto cell : temporaryBlocked) {
            if (cell.x < 0 || cell.y < 0
                || static_cast<std::uint32_t>(cell.x) >= _cols
                || static_cast<std::uint32_t>(cell.y) >= _rows)
                return TileWalkStatus2D::Invalid;
            occupied[static_cast<std::size_t>(cell.y) * _cols
                + static_cast<std::uint32_t>(cell.x)] = 1;
        }
        for (std::size_t i = fromWaypoint; i < plan.cells.size(); ++i) {
            const auto cell = plan.cells[i];
            if (cell.x < 0 || cell.y < 0
                || static_cast<std::uint64_t>(cell.x) + plan.footprint.width > _cols
                || static_cast<std::uint64_t>(cell.y) + plan.footprint.height > _rows)
                return TileWalkStatus2D::Invalid;
            if (i > fromWaypoint) {
                const auto dx = static_cast<std::int64_t>(cell.x) - plan.cells[i - 1].x;
                const auto dy = static_cast<std::int64_t>(cell.y) - plan.cells[i - 1].y;
                if (!((dx == 1 || dx == -1) && dy == 0)
                    && !((dy == 1 || dy == -1) && dx == 0))
                    return TileWalkStatus2D::Invalid;
            }
            for (std::uint32_t y = static_cast<std::uint32_t>(cell.y);
                 y < static_cast<std::uint32_t>(cell.y) + plan.footprint.height; ++y)
                for (std::uint32_t x = static_cast<std::uint32_t>(cell.x);
                     x < static_cast<std::uint32_t>(cell.x) + plan.footprint.width; ++x)
                    if (occupied[static_cast<std::size_t>(y) * _cols + x])
                        return TileWalkStatus2D::NoPath;
        }
        validatedToken = _token;
        return TileWalkStatus2D::Ok;
    } catch (const std::bad_alloc&) {
        return TileWalkStatus2D::Capacity;
    }
}

TileWalkStatus2D TileWalkGrid2D::findLeastCostPath(
    const TileEditJournal2D& journal, TileCoord start, TileCoord goal,
    std::span<const TileWalkCellCost2D> costOverrides,
    std::span<const TileCoord> temporaryBlocked, std::size_t maxVisited,
    std::vector<TileCoord>& out, std::uint64_t& totalCost) const noexcept {
    if (!maxVisited || maxVisited > kMaxCells || costOverrides.size() > 4096
        || temporaryBlocked.size() > 4096)
        return TileWalkStatus2D::Invalid;
    try {
        const auto status = currentStatus(journal);
        if (status != TileWalkStatus2D::Ok) return status;
        const auto inside = [&](TileCoord c) noexcept {
            return c.x >= 0 && c.y >= 0 && static_cast<std::uint32_t>(c.x) < _cols
                && static_cast<std::uint32_t>(c.y) < _rows;
        };
        if (!inside(start) || !inside(goal)) return TileWalkStatus2D::Invalid;
        const auto index = [&](TileCoord c) noexcept {
            return static_cast<std::size_t>(c.y) * _cols
                + static_cast<std::uint32_t>(c.x);
        };
        std::vector<std::uint8_t> blocked = _blocked;
        for (const auto cell : temporaryBlocked) {
            if (!inside(cell)) return TileWalkStatus2D::Invalid;
            blocked[index(cell)] = 1;
        }
        std::vector<std::uint8_t> costs(_blocked.size(), 1);
        std::vector<std::size_t> positions;
        positions.reserve(costOverrides.size());
        for (const auto& overrideCost : costOverrides) {
            if (!inside(overrideCost.cell) || !overrideCost.enteringCost)
                return TileWalkStatus2D::Invalid;
            const auto position = index(overrideCost.cell);
            costs[position] = overrideCost.enteringCost;
            positions.push_back(position);
        }
        std::sort(positions.begin(), positions.end());
        if (std::adjacent_find(positions.begin(), positions.end()) != positions.end())
            return TileWalkStatus2D::Invalid;
        const auto first = index(start), last = index(goal);
        if (blocked[first] || blocked[last]) return TileWalkStatus2D::NoPath;

        struct Node {
            std::uint64_t cost;
            std::uint32_t cell;
        };
        const auto greaterNode = [](Node a, Node b) noexcept {
            return a.cost == b.cost ? a.cell > b.cell : a.cost > b.cost;
        };
        std::priority_queue<Node, std::vector<Node>, decltype(greaterNode)>
            frontier(greaterNode);
        std::vector<std::uint64_t> distance(_blocked.size(),
            std::numeric_limits<std::uint64_t>::max());
        std::vector<std::int32_t> parent(_blocked.size(), -1);
        std::vector<std::uint8_t> settled(_blocked.size());
        distance[first] = 0;
        parent[first] = static_cast<std::int32_t>(first);
        frontier.push({0, static_cast<std::uint32_t>(first)});
        std::size_t visited = 0;
        while (!frontier.empty() && visited < maxVisited) {
            const auto node = frontier.top();
            frontier.pop();
            if (settled[node.cell] || node.cost != distance[node.cell]) continue;
            settled[node.cell] = 1;
            ++visited;
            if (node.cell == last) {
                std::vector<TileCoord> result;
                for (auto i = node.cell;; i = static_cast<std::uint32_t>(parent[i])) {
                    result.push_back({static_cast<std::int32_t>(i % _cols),
                        static_cast<std::int32_t>(i / _cols)});
                    if (i == first) break;
                }
                std::reverse(result.begin(), result.end());
                out.swap(result);
                totalCost = node.cost;
                return TileWalkStatus2D::Ok;
            }
            const auto x = node.cell % _cols, y = node.cell / _cols;
            const auto visit = [&](std::size_t next) {
                if (blocked[next] || settled[next]) return;
                const auto candidate = node.cost + costs[next];
                if (candidate >= distance[next]) return;
                distance[next] = candidate;
                parent[next] = static_cast<std::int32_t>(node.cell);
                frontier.push({candidate, static_cast<std::uint32_t>(next)});
            };
            if (x) visit(node.cell - 1);
            if (y) visit(node.cell - _cols);
            if (x + 1 < _cols) visit(node.cell + 1);
            if (y + 1 < _rows) visit(node.cell + _cols);
        }
        while (!frontier.empty()
            && (settled[frontier.top().cell]
                || frontier.top().cost != distance[frontier.top().cell]))
            frontier.pop();
        return frontier.empty() ? TileWalkStatus2D::NoPath
            : TileWalkStatus2D::BudgetExceeded;
    } catch (const std::bad_alloc&) {
        return TileWalkStatus2D::Capacity;
    }
}

TileWalkStatus2D projectTileWalkAnchors2D(
    const Tilemap& map, std::span<const TileCoord> anchors,
    TileWalkFootprint2D footprint,
    std::vector<ayt::math::FVector2>& out) noexcept {
    if (anchors.empty() || anchors.size() > TileWalkGrid2D::kMaxPlanCells
        || !map.cols || !map.rows || !map.tileWidth || !map.tileHeight
        || !footprint.width || !footprint.height
        || footprint.width > 16 || footprint.height > 16
        || !std::isfinite(map.cellOrigin.x) || !std::isfinite(map.cellOrigin.y))
        return TileWalkStatus2D::Invalid;
    try {
        std::vector<ayt::math::FVector2> candidate;
        candidate.reserve(anchors.size());
        constexpr auto maxFloat = static_cast<double>(
            std::numeric_limits<float>::max());
        for (const auto cell : anchors) {
            if (cell.x < 0 || cell.y < 0
                || static_cast<std::uint64_t>(cell.x) + footprint.width > map.cols
                || static_cast<std::uint64_t>(cell.y) + footprint.height > map.rows)
                return TileWalkStatus2D::Invalid;
            const auto x = static_cast<double>(map.cellOrigin.x)
                + (static_cast<double>(cell.x) + footprint.width * 0.5)
                    * map.tileWidth;
            const auto y = static_cast<double>(map.cellOrigin.y)
                + (static_cast<double>(cell.y) + footprint.height * 0.5)
                    * map.tileHeight;
            if (!std::isfinite(x) || !std::isfinite(y)
                || std::abs(x) > maxFloat || std::abs(y) > maxFloat)
                return TileWalkStatus2D::Invalid;
            candidate.push_back({static_cast<float>(x), static_cast<float>(y)});
        }
        out.swap(candidate);
        return TileWalkStatus2D::Ok;
    } catch (const std::bad_alloc&) {
        return TileWalkStatus2D::Capacity;
    }
}

} // namespace ayt::ay2d

#include "AY2D/FacilityNetwork2D.h"

#include <algorithm>
#include <limits>
#include <map>
#include <new>
#include <numeric>
#include <queue>
#include <utility>

namespace ayt::ay2d {
namespace {
constexpr std::uint8_t kNorth = 1, kEast = 2, kSouth = 4, kWest = 8;
constexpr std::size_t kMaxRoutePushes = 65536;
struct Route {
    std::size_t from = 0, to = 0;
    std::uint32_t remaining = 0;
    std::uint16_t resistance = 1;
};
bool adjacentAndOpen(const FacilityNode2D& from,
    const FacilityNode2D& to) noexcept {
    if (from.resource != to.resource) return false;
    const auto dx = to.cell.x - from.cell.x;
    const auto dy = to.cell.y - from.cell.y;
    return (dx == 1 && dy == 0 && (from.ports & kEast)
            && (to.ports & kWest))
        || (dx == -1 && dy == 0 && (from.ports & kWest)
            && (to.ports & kEast))
        || (dx == 0 && dy == 1 && (from.ports & kSouth)
            && (to.ports & kNorth))
        || (dx == 0 && dy == -1 && (from.ports & kNorth)
            && (to.ports & kSouth));
}
} // namespace

FacilityStep2D FacilityNetwork2D::stepTransport(std::uint64_t nextTick,
    std::span<const FacilityTransportEdge2D> supplied,
    bool captureTransfers) noexcept {
    FacilityStep2D report;
    report.tick = _tick;
    report.topologyRevision = _topologyRevision;
    if (!_cols || !_rows) {
        report.error = FacilityError2D::Invalid;
        return report;
    }
    if (_tick == std::numeric_limits<std::uint64_t>::max()
        || nextTick != _tick + 1) {
        report.error = FacilityError2D::InvalidTick;
        return report;
    }
    if (supplied.size() > 4 * kMaxNodes) {
        report.error = FacilityError2D::Capacity;
        return report;
    }
    try {
        const auto count = _nodes.size();
        std::map<std::uint64_t, std::size_t> index;
        for (std::size_t i = 0; i < count; ++i)
            index.emplace(_nodes[i].id, i);
        std::map<std::pair<std::uint64_t, std::uint64_t>, bool> unique;
        std::vector<Route> routes;
        routes.reserve(supplied.size());
        std::vector<std::vector<std::size_t>> incoming(count);
        std::vector<std::size_t> parent(count);
        std::iota(parent.begin(), parent.end(), 0);
        const auto root = [&](std::size_t i) {
            while (parent[i] != i) i = parent[i];
            return i;
        };
        const auto join = [&](std::size_t a, std::size_t b) {
            a = root(a); b = root(b);
            parent[std::max(a, b)] = std::min(a, b);
        };
        for (const auto& edge : supplied) {
            if (!edge.fromId || !edge.toId || edge.fromId == edge.toId
                || !edge.capacity || edge.capacity > kMaxAmount
                || !edge.resistance || edge.resistance > 1000
                || !index.contains(edge.fromId) || !index.contains(edge.toId)
                || !unique.emplace(std::pair{edge.fromId, edge.toId}, true).second) {
                report.error = FacilityError2D::Invalid;
                return report;
            }
            const auto from = index.at(edge.fromId), to = index.at(edge.toId);
            if (!adjacentAndOpen(_nodes[from], _nodes[to])) {
                report.error = FacilityError2D::Invalid;
                return report;
            }
            incoming[to].push_back(routes.size());
            routes.push_back({from, to, edge.capacity, edge.resistance});
            join(from, to);
        }
        for (auto& list : incoming)
            std::sort(list.begin(), list.end(), [&](std::size_t a,
                std::size_t b) { return _nodes[routes[a].from].id
                    < _nodes[routes[b].from].id; });

        std::vector<std::uint64_t> supply(count);
        std::vector<FacilityNode2D> candidate = _nodes;
        report.nodes.resize(count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto& node = _nodes[i];
            supply[i] = static_cast<std::uint64_t>(node.stored)
                + node.production;
            report.generated += node.production;
            report.storedBefore += node.stored;
            report.nodes[i].id = node.id;
            report.nodes[i].networkId = _nodes[root(i)].id;
            report.nodes[i].generated = node.production;
            candidate[i].stored = 0;
        }
        for (std::size_t i = 0; i < count; ++i)
            if (root(i) == i) ++report.networkCount;

        std::vector<std::size_t> pathEdge(count, 0);
        std::vector<std::uint64_t> distance(count);
        using SearchEntry = std::pair<std::uint64_t, std::size_t>;
        std::priority_queue<SearchEntry, std::vector<SearchEntry>,
            std::greater<SearchEntry>> queue;
        std::size_t pushes = 0;
        bool exhausted = false;
        const auto pull = [&](std::size_t sink, std::uint64_t wanted,
                              bool toStorage) {
            std::uint64_t moved = std::min(wanted, supply[sink]);
            if (captureTransfers && moved)
                report.transfers.push_back({_nodes[sink].id,
                    _nodes[sink].id, static_cast<std::uint32_t>(moved),
                    toStorage});
            supply[sink] -= moved;
            wanted -= moved;
            while (wanted) {
                if (pushes == kMaxRoutePushes) {
                    exhausted = true;
                    break;
                }
                std::fill(distance.begin(), distance.end(),
                    std::numeric_limits<std::uint64_t>::max());
                queue = decltype(queue){};
                queue.emplace(0, sink);
                distance[sink] = 0;
                std::size_t source = count;
                while (!queue.empty()) {
                    const auto [cost, current] = queue.top();
                    queue.pop();
                    if (cost != distance[current]) continue;
                    if (current != sink && supply[current]) {
                        source = current;
                        break;
                    }
                    for (const auto routeIndex : incoming[current]) {
                        const auto& route = routes[routeIndex];
                        if (!route.remaining) continue;
                        const auto nextCost = cost + route.resistance;
                        if (nextCost < distance[route.from]
                            || (nextCost == distance[route.from]
                                && _nodes[route.to].id
                                    < _nodes[routes[pathEdge[route.from]].to].id)) {
                            distance[route.from] = nextCost;
                            pathEdge[route.from] = routeIndex;
                            queue.emplace(nextCost, route.from);
                        }
                    }
                }
                if (source == count) break;
                std::uint64_t amount = std::min(wanted, supply[source]);
                for (auto node = source; node != sink;
                    node = routes[pathEdge[node]].to)
                    amount = std::min<std::uint64_t>(amount,
                        routes[pathEdge[node]].remaining);
                for (auto node = source; node != sink;
                    node = routes[pathEdge[node]].to)
                    routes[pathEdge[node]].remaining -=
                        static_cast<std::uint32_t>(amount);
                supply[source] -= amount;
                wanted -= amount;
                moved += amount;
                if (captureTransfers)
                    report.transfers.push_back({_nodes[source].id,
                        _nodes[sink].id, static_cast<std::uint32_t>(amount),
                        toStorage});
                ++pushes;
            }
            return moved;
        };

        std::vector<std::size_t> consumers(count);
        std::iota(consumers.begin(), consumers.end(), 0);
        std::sort(consumers.begin(), consumers.end(), [&](std::size_t a,
            std::size_t b) {
            return _nodes[a].priority == _nodes[b].priority
                ? _nodes[a].id < _nodes[b].id
                : _nodes[a].priority > _nodes[b].priority;
        });
        for (const auto i : consumers) {
            const auto amount = pull(i, _nodes[i].demand, false);
            if (exhausted) {
                report.error = FacilityError2D::Capacity;
                report.nodes.clear();
                report.transfers.clear();
                return report;
            }
            report.nodes[i].delivered = static_cast<std::uint32_t>(amount);
            report.nodes[i].unmet = _nodes[i].demand
                - static_cast<std::uint32_t>(amount);
            report.delivered += amount;
        }
        for (std::size_t i = 0; i < count; ++i) {
            const auto amount = pull(i, _nodes[i].storageCapacity, true);
            if (exhausted) {
                report.error = FacilityError2D::Capacity;
                report.nodes.clear();
                report.transfers.clear();
                return report;
            }
            candidate[i].stored = static_cast<std::uint32_t>(amount);
            report.nodes[i].storedAfter = static_cast<std::uint32_t>(amount);
            report.storedAfter += amount;
        }
        for (const auto remaining : supply) report.spilled += remaining;
        if (report.storedBefore + report.generated != report.delivered
            + report.storedAfter + report.spilled) {
            report.error = FacilityError2D::Invalid;
            report.nodes.clear();
            report.transfers.clear();
            return report;
        }
        _nodes.swap(candidate);
        _tick = nextTick;
        report.tick = nextTick;
        return report;
    } catch (const std::bad_alloc&) {
        report.error = FacilityError2D::Capacity;
        report.nodes.clear();
        report.transfers.clear();
        return report;
    }
}

} // namespace ayt::ay2d

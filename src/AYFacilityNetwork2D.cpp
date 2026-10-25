#include "AY2D/FacilityNetwork2D.h"

#include <algorithm>
#include <limits>
#include <map>
#include <new>
#include <numeric>
#include <utility>

namespace ayt::ay2d {
namespace {
constexpr std::uint8_t kKnownPorts = 15;
constexpr std::uint8_t kNorth = 1, kEast = 2, kSouth = 4, kWest = 8;

bool sameCell(TileCoord a, TileCoord b) noexcept {
    return a.x == b.x && a.y == b.y;
}
bool sameTopology(const FacilityNode2D& a,
    const FacilityNode2D& b) noexcept {
    return sameCell(a.cell, b.cell) && a.resource == b.resource
        && a.ports == b.ports;
}
bool validNode(const FacilityNode2D& node, std::uint32_t cols,
    std::uint32_t rows) noexcept {
    return node.id && node.resource && node.cell.x >= 0 && node.cell.y >= 0
        && static_cast<std::uint32_t>(node.cell.x) < cols
        && static_cast<std::uint32_t>(node.cell.y) < rows
        && (node.ports & ~kKnownPorts) == 0
        && node.production <= FacilityNetwork2D::kMaxAmount
        && node.demand <= FacilityNetwork2D::kMaxAmount
        && node.storageCapacity <= FacilityNetwork2D::kMaxAmount
        && node.stored <= node.storageCapacity;
}
void appendHash(std::uint64_t& hash, std::uint64_t value) noexcept {
    for (unsigned i = 0; i < 8; ++i) {
        hash ^= static_cast<std::uint8_t>(value >> (8 * i));
        hash *= 1099511628211ull;
    }
}
}

bool FacilityNetwork2D::valid(const FacilityNode2D& node) const noexcept {
    return validNode(node, _cols, _rows);
}

FacilityError2D FacilityNetwork2D::initialize(std::uint32_t cols,
    std::uint32_t rows) noexcept {
    if (!cols || !rows || cols > kMaxDimension || rows > kMaxDimension)
        return FacilityError2D::Invalid;
    _nodes.clear();
    _cols = cols;
    _rows = rows;
    _tick = 0;
    _topologyRevision = 0;
    return FacilityError2D::None;
}

FacilityError2D FacilityNetwork2D::upsert(FacilityNode2D value) noexcept {
    if (!valid(value)) return FacilityError2D::Invalid;
    const auto it = std::lower_bound(_nodes.begin(), _nodes.end(), value.id,
        [](const FacilityNode2D& node, std::uint64_t id) {
            return node.id < id;
        });
    const bool exists = it != _nodes.end() && it->id == value.id;
    if (exists && *it == value) return FacilityError2D::None;
    for (const auto& node : _nodes)
        if (node.id != value.id && sameCell(node.cell, value.cell))
            return FacilityError2D::Invalid;
    if (!exists && _nodes.size() == kMaxNodes)
        return FacilityError2D::Capacity;
    const bool topologyChanged = !exists || !sameTopology(*it, value);
    if (topologyChanged && _topologyRevision ==
            std::numeric_limits<std::uint64_t>::max())
        return FacilityError2D::Capacity;
    if (exists) {
        *it = value;
    } else {
        try {
            _nodes.insert(it, value);
        } catch (const std::bad_alloc&) {
            return FacilityError2D::Capacity;
        }
    }
    if (topologyChanged) ++_topologyRevision;
    return FacilityError2D::None;
}

FacilityError2D FacilityNetwork2D::erase(std::uint64_t id) noexcept {
    const auto it = std::lower_bound(_nodes.begin(), _nodes.end(), id,
        [](const FacilityNode2D& node, std::uint64_t key) {
            return node.id < key;
        });
    if (it == _nodes.end() || it->id != id) return FacilityError2D::NotFound;
    if (_topologyRevision == std::numeric_limits<std::uint64_t>::max())
        return FacilityError2D::Capacity;
    _nodes.erase(it);
    ++_topologyRevision;
    return FacilityError2D::None;
}

const FacilityNode2D* FacilityNetwork2D::node(std::uint64_t id) const noexcept {
    const auto it = std::lower_bound(_nodes.begin(), _nodes.end(), id,
        [](const FacilityNode2D& node, std::uint64_t key) {
            return node.id < key;
        });
    return it != _nodes.end() && it->id == id ? &*it : nullptr;
}

FacilityStep2D FacilityNetwork2D::step(std::uint64_t nextTick) noexcept {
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
    try {
        const auto count = _nodes.size();
        std::vector<std::size_t> parent(count);
        std::iota(parent.begin(), parent.end(), 0);
        const auto root = [&](std::size_t index) {
            while (parent[index] != index) index = parent[index];
            return index;
        };
        const auto join = [&](std::size_t a, std::size_t b) {
            a = root(a); b = root(b);
            parent[std::max(a, b)] = std::min(a, b);
        };
        std::map<std::pair<std::int32_t, std::int32_t>, std::size_t> byCell;
        for (std::size_t i = 0; i < count; ++i)
            byCell.emplace(std::pair{_nodes[i].cell.x, _nodes[i].cell.y}, i);
        for (std::size_t i = 0; i < count; ++i) {
            const auto& node = _nodes[i];
            if (node.ports & kEast) {
                const auto neighbor = byCell.find({node.cell.x + 1, node.cell.y});
                if (neighbor != byCell.end()) {
                    const auto& other = _nodes[neighbor->second];
                    if (other.resource == node.resource && (other.ports & kWest))
                        join(i, neighbor->second);
                }
            }
            if (node.ports & kSouth) {
                const auto neighbor = byCell.find({node.cell.x, node.cell.y + 1});
                if (neighbor != byCell.end()) {
                    const auto& other = _nodes[neighbor->second];
                    if (other.resource == node.resource && (other.ports & kNorth))
                        join(i, neighbor->second);
                }
            }
        }
        std::map<std::size_t, std::vector<std::size_t>> groups;
        for (std::size_t i = 0; i < count; ++i)
            groups[root(i)].push_back(i);
        std::vector<FacilityNode2D> candidate = _nodes;
        report.nodes.resize(count);
        report.networkCount = static_cast<std::uint32_t>(groups.size());
        for (const auto& [head, members] : groups) {
            std::uint64_t available = 0;
            for (const auto index : members) {
                const auto& value = _nodes[index];
                available += value.stored + static_cast<std::uint64_t>(value.production);
                report.generated += value.production;
                report.storedBefore += value.stored;
                auto& flow = report.nodes[index];
                flow.id = value.id;
                flow.networkId = _nodes[head].id;
                flow.generated = value.production;
            }
            auto consumers = members;
            std::sort(consumers.begin(), consumers.end(),
                [&](std::size_t a, std::size_t b) {
                    return _nodes[a].priority == _nodes[b].priority
                        ? _nodes[a].id < _nodes[b].id
                        : _nodes[a].priority > _nodes[b].priority;
                });
            for (const auto index : consumers) {
                const auto demand = _nodes[index].demand;
                const auto delivered = static_cast<std::uint32_t>(
                    std::min<std::uint64_t>(available, demand));
                available -= delivered;
                report.delivered += delivered;
                report.nodes[index].delivered = delivered;
                report.nodes[index].unmet = demand - delivered;
            }
            for (const auto index : members) {
                const auto stored = static_cast<std::uint32_t>(
                    std::min<std::uint64_t>(available,
                        _nodes[index].storageCapacity));
                available -= stored;
                candidate[index].stored = stored;
                report.nodes[index].storedAfter = stored;
                report.storedAfter += stored;
            }
            report.spilled += available;
        }
        if (report.storedBefore + report.generated != report.delivered
            + report.storedAfter + report.spilled) {
            report.error = FacilityError2D::Invalid;
            report.nodes.clear();
            return report;
        }
        _nodes.swap(candidate);
        _tick = nextTick;
        report.tick = nextTick;
        return report;
    } catch (const std::bad_alloc&) {
        report.error = FacilityError2D::Capacity;
        report.nodes.clear();
        return report;
    }
}

FacilitySnapshot2D FacilityNetwork2D::snapshot() const {
    return {1, _cols, _rows, _tick, _topologyRevision, _nodes};
}

FacilityError2D FacilityNetwork2D::restore(
    const FacilitySnapshot2D& state) noexcept {
    if (state.schema != 1 || !state.cols || !state.rows
        || state.cols > kMaxDimension || state.rows > kMaxDimension
        || state.nodes.size() > kMaxNodes)
        return FacilityError2D::Invalid;
    std::uint64_t previous = 0;
    try {
        std::map<std::pair<std::int32_t, std::int32_t>, bool> occupied;
        for (const auto& node : state.nodes) {
            if (!validNode(node, state.cols, state.rows) || node.id <= previous
                || !occupied.emplace(std::pair{node.cell.x, node.cell.y}, true).second)
                return FacilityError2D::Invalid;
            previous = node.id;
        }
        auto staged = state.nodes;
        _nodes.swap(staged);
        _cols = state.cols;
        _rows = state.rows;
        _tick = state.tick;
        _topologyRevision = state.topologyRevision;
        return FacilityError2D::None;
    } catch (const std::bad_alloc&) {
        return FacilityError2D::Capacity;
    }
}

void FacilityNetwork2D::swapState(FacilityNetwork2D& other) noexcept {
    using std::swap;
    swap(_cols, other._cols);
    swap(_rows, other._rows);
    swap(_tick, other._tick);
    swap(_topologyRevision, other._topologyRevision);
    _nodes.swap(other._nodes);
}

std::uint64_t FacilityNetwork2D::checksum() const noexcept {
    std::uint64_t hash = 14695981039346656037ull;
    appendHash(hash, _cols); appendHash(hash, _rows);
    appendHash(hash, _tick); appendHash(hash, _topologyRevision);
    for (const auto& node : _nodes) {
        appendHash(hash, node.id);
        appendHash(hash, static_cast<std::uint32_t>(node.cell.x));
        appendHash(hash, static_cast<std::uint32_t>(node.cell.y));
        appendHash(hash, node.resource); appendHash(hash, node.ports);
        appendHash(hash, node.production); appendHash(hash, node.demand);
        appendHash(hash, node.storageCapacity); appendHash(hash, node.stored);
        appendHash(hash, static_cast<std::uint32_t>(node.priority));
    }
    return hash;
}

} // namespace ayt::ay2d

#include "AY2D/FacilityLogic2D.h"

#include <algorithm>
#include <limits>
#include <map>
#include <new>
#include <utility>

namespace ayt::ay2d {
namespace {
constexpr std::uint8_t kPorts = 0x0f;
constexpr std::int32_t kDx[4] = {0, 1, 0, -1};
constexpr std::int32_t kDy[4] = {-1, 0, 1, 0};
constexpr std::uint64_t kOffset = 14695981039346656037ull;
constexpr std::uint64_t kPrime = 1099511628211ull;

void hash64(std::uint64_t& value, std::uint64_t item) noexcept {
    for (unsigned i = 0; i < 8; ++i) {
        value ^= (item >> (8 * i)) & 0xffu;
        value *= kPrime;
    }
}
} // namespace

bool FacilityLogicNetwork2D::valid(const FacilityLogicNode2D& value) const noexcept {
    if (!value.id || value.cell.x < 0 || value.cell.y < 0
        || static_cast<std::uint32_t>(value.cell.x) >= cols_
        || static_cast<std::uint32_t>(value.cell.y) >= rows_
        || (value.inputPorts & ~kPorts) || (value.outputPorts & ~kPorts)
        || value.gate > FacilityLogicGate2D::Xor) return false;
    return value.gate == FacilityLogicGate2D::Source
        ? value.inputPorts == 0 && value.outputPorts != 0
        : value.inputPorts != 0;
}

FacilityLogicError2D FacilityLogicNetwork2D::initialize(
    std::uint32_t cols, std::uint32_t rows) noexcept {
    if (!cols || !rows || cols > kMaxDimension || rows > kMaxDimension)
        return FacilityLogicError2D::Invalid;
    cols_ = cols; rows_ = rows;
    tick_ = 0; topologyRevision_ = 1;
    nodes_.clear();
    return FacilityLogicError2D::None;
}

FacilityLogicError2D FacilityLogicNetwork2D::upsert(
    FacilityLogicNode2D value) noexcept {
    if (!valid(value)) return FacilityLogicError2D::Invalid;
    const auto it = std::lower_bound(nodes_.begin(), nodes_.end(), value.id,
        [](const FacilityLogicNode2D& node, std::uint64_t id) {
            return node.id < id;
        });
    for (const auto& existing : nodes_)
        if (existing.id != value.id && existing.cell.x == value.cell.x
            && existing.cell.y == value.cell.y)
            return FacilityLogicError2D::Invalid;
    if (it != nodes_.end() && it->id == value.id) {
        value.outputValue = it->outputValue;
        if (*it == value) return FacilityLogicError2D::None;
        const bool topologyChanged = it->cell.x != value.cell.x
            || it->cell.y != value.cell.y || it->gate != value.gate
            || it->inputPorts != value.inputPorts
            || it->outputPorts != value.outputPorts;
        if (topologyChanged
            && topologyRevision_ == std::numeric_limits<std::uint64_t>::max())
            return FacilityLogicError2D::Capacity;
        *it = value;
        if (topologyChanged) ++topologyRevision_;
        return FacilityLogicError2D::None;
    }
    if (nodes_.size() == kMaxNodes
        || topologyRevision_ == std::numeric_limits<std::uint64_t>::max())
        return FacilityLogicError2D::Capacity;
    value.outputValue = false;
    try {
        nodes_.insert(it, value);
        ++topologyRevision_;
        return FacilityLogicError2D::None;
    } catch (const std::bad_alloc&) {
        return FacilityLogicError2D::Capacity;
    }
}

FacilityLogicError2D FacilityLogicNetwork2D::erase(std::uint64_t id) noexcept {
    const auto it = std::lower_bound(nodes_.begin(), nodes_.end(), id,
        [](const FacilityLogicNode2D& node, std::uint64_t key) {
            return node.id < key;
        });
    if (it == nodes_.end() || it->id != id)
        return FacilityLogicError2D::NotFound;
    if (topologyRevision_ == std::numeric_limits<std::uint64_t>::max())
        return FacilityLogicError2D::Capacity;
    nodes_.erase(it);
    ++topologyRevision_;
    return FacilityLogicError2D::None;
}

FacilityLogicError2D FacilityLogicNetwork2D::setSource(
    std::uint64_t id, bool value) noexcept {
    const auto it = std::lower_bound(nodes_.begin(), nodes_.end(), id,
        [](const FacilityLogicNode2D& node, std::uint64_t key) {
            return node.id < key;
        });
    if (it == nodes_.end() || it->id != id)
        return FacilityLogicError2D::NotFound;
    if (it->gate != FacilityLogicGate2D::Source)
        return FacilityLogicError2D::Invalid;
    it->sourceValue = value;
    return FacilityLogicError2D::None;
}

const FacilityLogicNode2D* FacilityLogicNetwork2D::node(
    std::uint64_t id) const noexcept {
    const auto it = std::lower_bound(nodes_.begin(), nodes_.end(), id,
        [](const FacilityLogicNode2D& item, std::uint64_t key) {
            return item.id < key;
        });
    return it == nodes_.end() || it->id != id ? nullptr : &*it;
}

bool FacilityLogicNetwork2D::output(std::uint64_t id) const noexcept {
    const auto* value = node(id);
    return value && value->outputValue;
}

FacilityLogicStep2D FacilityLogicNetwork2D::step(
    std::uint64_t nextTick) noexcept {
    FacilityLogicStep2D result;
    result.tick = tick_;
    result.topologyRevision = topologyRevision_;
    if (!cols_ || !rows_ || tick_ == std::numeric_limits<std::uint64_t>::max()
        || nextTick != tick_ + 1) {
        result.error = FacilityLogicError2D::InvalidTick;
        return result;
    }
    try {
        std::map<std::pair<std::int32_t, std::int32_t>, std::size_t> byCell;
        for (std::size_t i = 0; i < nodes_.size(); ++i)
            byCell.emplace(std::pair{nodes_[i].cell.x, nodes_[i].cell.y}, i);
        std::vector<bool> next(nodes_.size(), false);
        result.changed.reserve(nodes_.size());
        for (std::size_t i = 0; i < nodes_.size(); ++i) {
            const auto& node = nodes_[i];
            unsigned connected = 0, high = 0;
            for (unsigned direction = 0; direction < 4; ++direction) {
                if (!(node.inputPorts & (1u << direction))) continue;
                const auto found = byCell.find({node.cell.x + kDx[direction],
                    node.cell.y + kDy[direction]});
                if (found == byCell.end()) continue;
                const auto& sender = nodes_[found->second];
                if (!(sender.outputPorts & (1u << ((direction + 2) & 3))))
                    continue;
                ++connected;
                high += sender.outputValue ? 1u : 0u;
            }
            bool value = false;
            switch (node.gate) {
            case FacilityLogicGate2D::Source: value = node.sourceValue; break;
            case FacilityLogicGate2D::Relay:
            case FacilityLogicGate2D::Or: value = high != 0; break;
            case FacilityLogicGate2D::And:
                value = connected != 0 && high == connected; break;
            case FacilityLogicGate2D::Not:
                value = connected != 0 && high == 0; break;
            case FacilityLogicGate2D::Xor: value = (high & 1u) != 0; break;
            }
            next[i] = value;
            if (value != node.outputValue)
                result.changed.push_back({node.id, value});
        }
        for (std::size_t i = 0; i < nodes_.size(); ++i)
            nodes_[i].outputValue = next[i];
        tick_ = nextTick;
        result.tick = tick_;
        return result;
    } catch (const std::bad_alloc&) {
        result.changed.clear();
        result.error = FacilityLogicError2D::Capacity;
        return result;
    }
}

FacilityLogicSnapshot2D FacilityLogicNetwork2D::snapshot() const {
    return {1, cols_, rows_, tick_, topologyRevision_, nodes_};
}

FacilityLogicError2D FacilityLogicNetwork2D::restore(
    const FacilityLogicSnapshot2D& state) noexcept {
    if (state.schema != 1 || !state.cols || !state.rows
        || state.cols > kMaxDimension || state.rows > kMaxDimension
        || !state.topologyRevision || state.nodes.size() > kMaxNodes)
        return FacilityLogicError2D::Invalid;
    try {
        FacilityLogicNetwork2D candidate;
        candidate.cols_ = state.cols; candidate.rows_ = state.rows;
        candidate.tick_ = state.tick;
        candidate.topologyRevision_ = state.topologyRevision;
        std::map<std::pair<std::int32_t, std::int32_t>, bool> cells;
        std::uint64_t previous = 0;
        for (const auto& node : state.nodes) {
            if (!candidate.valid(node) || node.id <= previous
                || !cells.emplace(std::pair{node.cell.x, node.cell.y}, true).second)
                return FacilityLogicError2D::Invalid;
            candidate.nodes_.push_back(node);
            previous = node.id;
        }
        std::swap(cols_, candidate.cols_);
        std::swap(rows_, candidate.rows_);
        std::swap(tick_, candidate.tick_);
        std::swap(topologyRevision_, candidate.topologyRevision_);
        nodes_.swap(candidate.nodes_);
        return FacilityLogicError2D::None;
    } catch (const std::bad_alloc&) {
        return FacilityLogicError2D::Capacity;
    }
}

void FacilityLogicNetwork2D::swapState(FacilityLogicNetwork2D& other) noexcept {
    std::swap(cols_, other.cols_);
    std::swap(rows_, other.rows_);
    std::swap(tick_, other.tick_);
    std::swap(topologyRevision_, other.topologyRevision_);
    nodes_.swap(other.nodes_);
}

std::uint64_t FacilityLogicNetwork2D::checksum() const noexcept {
    auto value = kOffset;
    hash64(value, cols_); hash64(value, rows_);
    hash64(value, tick_); hash64(value, topologyRevision_);
    for (const auto& node : nodes_) {
        hash64(value, node.id);
        hash64(value, static_cast<std::uint32_t>(node.cell.x));
        hash64(value, static_cast<std::uint32_t>(node.cell.y));
        hash64(value, static_cast<std::uint8_t>(node.gate));
        hash64(value, node.inputPorts); hash64(value, node.outputPorts);
        hash64(value, node.sourceValue); hash64(value, node.outputValue);
    }
    return value;
}

} // namespace ayt::ay2d

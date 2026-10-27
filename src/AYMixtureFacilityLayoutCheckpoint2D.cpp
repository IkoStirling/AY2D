#include "AY2D/MixtureFacilityLayoutCheckpoint2D.h"

#include <algorithm>
#include <bit>
#include <limits>
#include <map>
#include <new>
#include <set>
#include <tuple>

namespace ayt::ay2d {
namespace {
constexpr std::size_t kMaxBytes = 66u * 1024u * 1024u;
constexpr std::size_t kHeaderBytes = 28;
constexpr std::size_t kPortBytes = 26;
constexpr std::size_t kEdgeBytes = 22;
constexpr std::size_t kMaxEdges = 16384;

void put8(std::vector<std::uint8_t>& out, std::uint8_t value) { out.push_back(value); }
void put16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    for (unsigned i = 0; i < 2; ++i) put8(out, std::uint8_t(value >> (8 * i)));
}
void put32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) put8(out, std::uint8_t(value >> (8 * i)));
}
void put64(std::vector<std::uint8_t>& out, std::uint64_t value) {
    for (unsigned i = 0; i < 8; ++i) put8(out, std::uint8_t(value >> (8 * i)));
}
std::uint64_t hashBytes(std::span<const std::uint8_t> bytes) noexcept {
    std::uint64_t value = 14695981039346656037ull;
    for (const auto byte : bytes) { value ^= byte; value *= 1099511628211ull; }
    return value;
}
struct Cursor {
    std::span<const std::uint8_t> bytes;
    std::size_t position = 0;
    bool get8(std::uint8_t& value) noexcept {
        if (position == bytes.size()) return false;
        value = bytes[position++]; return true;
    }
    bool get16(std::uint16_t& value) noexcept {
        value = 0;
        for (unsigned i = 0; i < 2; ++i) {
            std::uint8_t byte;
            if (!get8(byte)) return false;
            value |= std::uint16_t(byte) << (8 * i);
        }
        return true;
    }
    bool get32(std::uint32_t& value) noexcept {
        value = 0;
        for (unsigned i = 0; i < 4; ++i) {
            std::uint8_t byte;
            if (!get8(byte)) return false;
            value |= std::uint32_t(byte) << (8 * i);
        }
        return true;
    }
    bool get64(std::uint64_t& value) noexcept {
        value = 0;
        for (unsigned i = 0; i < 8; ++i) {
            std::uint8_t byte;
            if (!get8(byte)) return false;
            value |= std::uint64_t(byte) << (8 * i);
        }
        return true;
    }
};

bool reciprocal(const FacilityNode2D& from, const FacilityNode2D& to) noexcept {
    if (from.resource != to.resource) return false;
    const auto dx = to.cell.x - from.cell.x;
    const auto dy = to.cell.y - from.cell.y;
    if (dx == 1 && dy == 0) return (from.ports & 2) && (to.ports & 8);
    if (dx == -1 && dy == 0) return (from.ports & 8) && (to.ports & 2);
    if (dx == 0 && dy == 1) return (from.ports & 4) && (to.ports & 1);
    if (dx == 0 && dy == -1) return (from.ports & 1) && (to.ports & 4);
    return false;
}

bool validLayout(const MatterMixture2D& matter, const FacilityNetwork2D& facility,
                 const MixtureFacilityLayout2D& layout) {
    const auto facilityState = facility.snapshot();
    if (!matter.cols() || matter.cols() != facilityState.cols ||
        matter.rows() != facilityState.rows || matter.tick() != facility.tick() ||
        (layout.gravity.x == 0 && layout.gravity.y == 0) ||
        (layout.gravity.x != 0 && layout.gravity.y != 0) ||
        layout.gravity.x < -1 || layout.gravity.x > 1 ||
        layout.gravity.y < -1 || layout.gravity.y > 1 ||
        layout.ports.size() > FacilityNetwork2D::kMaxNodes ||
        layout.edges.size() > kMaxEdges || (!layout.directed && !layout.edges.empty()))
        return false;
    std::set<std::uint64_t> portNodes;
    std::set<std::tuple<std::int32_t, std::int32_t, std::uint32_t, std::uint8_t>> cells;
    std::map<std::uint32_t, std::pair<std::uint32_t, MatterFacilityChannel2D>> resources;
    for (const auto& port : layout.ports) {
        const auto* node = facility.node(port.nodeId);
        const auto* cell = matter.cell(port.cell);
        bool knownSpecies = false;
        for (std::uint32_t i = 0; i < matter.speciesCount(); ++i)
            knownSpecies |= matter.speciesIdAt(i) == port.speciesId;
        if (!port.nodeId || !node || !cell || cell->solid || !knownSpecies ||
            node->cell.x != port.cell.x || node->cell.y != port.cell.y ||
            port.maxPerTick > MatterGrid2D::kMaxMass ||
            port.channel > MatterFacilityChannel2D::Liquid ||
            port.direction > MatterFacilityDirection2D::Outlet ||
            !portNodes.insert(port.nodeId).second ||
            !cells.emplace(port.cell.x, port.cell.y, port.speciesId,
                static_cast<std::uint8_t>(port.channel)).second)
            return false;
        const auto [it, inserted] = resources.emplace(node->resource,
            std::pair{port.speciesId, port.channel});
        if (!inserted && it->second != std::pair{port.speciesId, port.channel})
            return false;
    }
    for (const auto& node : facilityState.nodes)
        if ((node.storageCapacity || node.stored) &&
            !resources.contains(node.resource))
            return false;
    std::set<std::pair<std::uint64_t, std::uint64_t>> edgeKeys;
    for (const auto& edge : layout.edges) {
        const auto* from = facility.node(edge.fromId);
        const auto* to = facility.node(edge.toId);
        if (!from || !to || !edge.capacity ||
            edge.capacity > FacilityNetwork2D::kMaxAmount ||
            edge.resistance < 1 || edge.resistance > 1000 ||
            !reciprocal(*from, *to) ||
            !edgeKeys.emplace(edge.fromId, edge.toId).second)
            return false;
    }
    return true;
}
}

MixtureFacilityCheckpointStatus2D encodeMixtureFacilityLayoutCheckpoint2D(
    const MatterMixture2D& matter, const FacilityNetwork2D& facility,
    const MixtureFacilityLayout2D& layout,
    std::vector<std::uint8_t>& out) noexcept {
    try {
        if (!validLayout(matter, facility, layout))
            return MixtureFacilityCheckpointStatus2D::InvalidState;
        std::vector<std::uint8_t> inner;
        const auto status = encodeMixtureFacilityCheckpoint2D(matter, facility, inner);
        if (status != MixtureFacilityCheckpointStatus2D::None) return status;
        const auto total = kHeaderBytes + inner.size() +
            layout.ports.size() * kPortBytes + layout.edges.size() * kEdgeBytes + 8;
        if (total > kMaxBytes) return MixtureFacilityCheckpointStatus2D::Capacity;
        auto ports = layout.ports;
        auto edges = layout.edges;
        std::sort(ports.begin(), ports.end(), [](const auto& a, const auto& b) {
            return a.nodeId < b.nodeId;
        });
        std::sort(edges.begin(), edges.end(), [](const auto& a, const auto& b) {
            return std::pair{a.fromId, a.toId} < std::pair{b.fromId, b.toId};
        });
        std::vector<std::uint8_t> candidate;
        candidate.reserve(total);
        for (const auto ch : {'A', 'Y', 'M', 'L'}) put8(candidate, ch);
        put16(candidate, 1);
        put16(candidate, layout.directed ? 1 : 0);
        put32(candidate, static_cast<std::uint32_t>(inner.size()));
        put32(candidate, static_cast<std::uint32_t>(ports.size()));
        put32(candidate, static_cast<std::uint32_t>(edges.size()));
        put32(candidate, std::bit_cast<std::uint32_t>(layout.gravity.x));
        put32(candidate, std::bit_cast<std::uint32_t>(layout.gravity.y));
        candidate.insert(candidate.end(), inner.begin(), inner.end());
        for (const auto& port : ports) {
            put64(candidate, port.nodeId);
            put32(candidate, std::bit_cast<std::uint32_t>(port.cell.x));
            put32(candidate, std::bit_cast<std::uint32_t>(port.cell.y));
            put32(candidate, port.speciesId);
            put8(candidate, static_cast<std::uint8_t>(port.channel));
            put8(candidate, static_cast<std::uint8_t>(port.direction));
            put32(candidate, port.maxPerTick);
        }
        for (const auto& edge : edges) {
            put64(candidate, edge.fromId);
            put64(candidate, edge.toId);
            put32(candidate, edge.capacity);
            put16(candidate, edge.resistance);
        }
        put64(candidate, hashBytes(candidate));
        out.swap(candidate);
        return MixtureFacilityCheckpointStatus2D::None;
    } catch (const std::bad_alloc&) {
        return MixtureFacilityCheckpointStatus2D::Capacity;
    }
}

MixtureFacilityCheckpointStatus2D restoreMixtureFacilityLayoutCheckpoint2D(
    std::span<const std::uint8_t> bytes, MatterMixture2D& matter,
    FacilityNetwork2D& facility, MixtureFacilityLayout2D& layout) noexcept {
    if (bytes.size() < kHeaderBytes + 8 || bytes.size() > kMaxBytes)
        return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    Cursor tail{bytes.last(8)};
    std::uint64_t expectedHash;
    if (!tail.get64(expectedHash) ||
        expectedHash != hashBytes(bytes.first(bytes.size() - 8)))
        return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    Cursor cursor{bytes};
    for (const auto expected : {'A', 'Y', 'M', 'L'}) {
        std::uint8_t actual;
        if (!cursor.get8(actual) || actual != expected)
            return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    }
    std::uint16_t version, flags;
    std::uint32_t innerSize, portCount, edgeCount, gravityX, gravityY;
    if (!cursor.get16(version) || !cursor.get16(flags) ||
        !cursor.get32(innerSize) || !cursor.get32(portCount) ||
        !cursor.get32(edgeCount) || !cursor.get32(gravityX) ||
        !cursor.get32(gravityY))
        return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    if (version != 1) return MixtureFacilityCheckpointStatus2D::UnsupportedVersion;
    if (flags > 1 || portCount > FacilityNetwork2D::kMaxNodes ||
        edgeCount > kMaxEdges || innerSize > bytes.size() - kHeaderBytes - 8 ||
        kHeaderBytes + std::size_t(innerSize) +
            std::size_t(portCount) * kPortBytes +
            std::size_t(edgeCount) * kEdgeBytes + 8 != bytes.size())
        return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    try {
        MatterMixture2D stagedMatter;
        FacilityNetwork2D stagedFacility;
        const auto inner = bytes.subspan(kHeaderBytes, innerSize);
        const auto restored = restoreMixtureFacilityCheckpoint2D(
            inner, stagedMatter, stagedFacility);
        if (restored != MixtureFacilityCheckpointStatus2D::None) return restored;
        cursor.position = kHeaderBytes + innerSize;
        MixtureFacilityLayout2D staged;
        staged.gravity = {std::bit_cast<std::int32_t>(gravityX),
                          std::bit_cast<std::int32_t>(gravityY)};
        staged.directed = flags == 1;
        staged.ports.reserve(portCount);
        staged.edges.reserve(edgeCount);
        for (std::uint32_t i = 0; i < portCount; ++i) {
            MixtureFacilityPort2D port;
            std::uint32_t x, y;
            std::uint8_t channelByte, directionByte;
            if (!cursor.get64(port.nodeId) || !cursor.get32(x) ||
                !cursor.get32(y) || !cursor.get32(port.speciesId) ||
                !cursor.get8(channelByte) || !cursor.get8(directionByte) ||
                !cursor.get32(port.maxPerTick))
                return MixtureFacilityCheckpointStatus2D::InvalidBytes;
            port.cell = {std::bit_cast<std::int32_t>(x),
                         std::bit_cast<std::int32_t>(y)};
            port.channel = static_cast<MatterFacilityChannel2D>(channelByte);
            port.direction = static_cast<MatterFacilityDirection2D>(directionByte);
            staged.ports.push_back(port);
        }
        for (std::uint32_t i = 0; i < edgeCount; ++i) {
            FacilityTransportEdge2D edge;
            if (!cursor.get64(edge.fromId) || !cursor.get64(edge.toId) ||
                !cursor.get32(edge.capacity) || !cursor.get16(edge.resistance))
                return MixtureFacilityCheckpointStatus2D::InvalidBytes;
            staged.edges.push_back(edge);
        }
        if (cursor.position != bytes.size() - 8 ||
            !validLayout(stagedMatter, stagedFacility, staged))
            return MixtureFacilityCheckpointStatus2D::InvalidState;
        matter.swapState(stagedMatter);
        facility.swapState(stagedFacility);
        using std::swap;
        swap(layout, staged);
        return MixtureFacilityCheckpointStatus2D::None;
    } catch (const std::bad_alloc&) {
        return MixtureFacilityCheckpointStatus2D::Capacity;
    }
}
} // namespace ayt::ay2d

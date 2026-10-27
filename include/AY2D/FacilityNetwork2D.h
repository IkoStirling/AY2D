#pragma once

#include "AY2D/TileCoord.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace ayt::ay2d {

enum class FacilityPort2D : std::uint8_t {
    North = 1, East = 2, South = 4, West = 8
};

/// One cell-mounted resource endpoint. Reciprocal adjacent ports with the
/// same nonzero resource ID share a bus. Amounts are abstract integer units.
struct FacilityNode2D {
    std::uint64_t id = 0;
    TileCoord cell{};
    std::uint32_t resource = 0;
    std::uint8_t ports = 0;
    std::uint32_t production = 0;
    std::uint32_t demand = 0;
    std::uint32_t storageCapacity = 0;
    std::uint32_t stored = 0;
    std::int32_t priority = 0;
    bool operator==(const FacilityNode2D& other) const noexcept {
        return id == other.id && cell.x == other.cell.x
            && cell.y == other.cell.y && resource == other.resource
            && ports == other.ports && production == other.production
            && demand == other.demand
            && storageCapacity == other.storageCapacity
            && stored == other.stored && priority == other.priority;
    }
};

struct FacilitySnapshot2D {
    std::uint32_t schema = 1;
    std::uint32_t cols = 0, rows = 0;
    std::uint64_t tick = 0, topologyRevision = 0;
    std::vector<FacilityNode2D> nodes;
};

enum class FacilityError2D : std::uint8_t {
    None, Invalid, NotFound, Capacity, InvalidTick
};

struct FacilityNodeFlow2D {
    std::uint64_t id = 0;
    std::uint64_t networkId = 0; // Smallest node ID in its connected bus.
    std::uint32_t generated = 0;
    std::uint32_t delivered = 0;
    std::uint32_t unmet = 0;
    std::uint32_t storedAfter = 0;
};

/// One exact source-to-destination allocation made by stepTransport. The
/// source is a node's combined old inventory and current production; a game
/// that tracks a carried property can split that source in stable pull order.
struct FacilityTransfer2D {
    std::uint64_t sourceId = 0, destinationId = 0;
    std::uint32_t amount = 0;
    bool toStorage = false;
};

struct FacilityStep2D {
    FacilityError2D error = FacilityError2D::None;
    std::uint64_t tick = 0, topologyRevision = 0;
    std::uint32_t networkCount = 0;
    std::uint64_t generated = 0, delivered = 0;
    std::uint64_t storedBefore = 0, storedAfter = 0, spilled = 0;
    std::vector<FacilityNodeFlow2D> nodes; // Ascending node ID.
    std::vector<FacilityTransfer2D> transfers; // Opt-in directed provenance.
};

/// A directed per-tick route between two adjacent nodes with reciprocal
/// physical ports and the same resource. Supplying only one direction models
/// a valve; capacity is shared by all deliveries through this directed edge.
/// Resistance is an authored route cost (1..1000), not a pressure or voltage.
/// The default of one preserves the original shortest-hop selection.
struct FacilityTransportEdge2D {
    std::uint64_t fromId = 0, toId = 0;
    std::uint32_t capacity = 0;
    std::uint16_t resistance = 1;
};

/// Bounded single-owner 2D facility bus. Edits invalidate topology; the next
/// step rebuilds components from reciprocal ports, then settles each bus in
/// priority order. A successful step conserves storedBefore + generated =
/// delivered + storedAfter + spilled. No callbacks or Box2D contacts are used.
class FacilityNetwork2D {
public:
    static constexpr std::uint32_t kMaxDimension = 1024;
    static constexpr std::size_t kMaxNodes = 4096;
    static constexpr std::uint32_t kMaxAmount = 1'000'000;

    [[nodiscard]] FacilityError2D initialize(std::uint32_t cols,
        std::uint32_t rows) noexcept;
    /// Upsert by stable ID; another node may not occupy the same cell.
    [[nodiscard]] FacilityError2D upsert(FacilityNode2D node) noexcept;
    [[nodiscard]] FacilityError2D erase(std::uint64_t id) noexcept;
    [[nodiscard]] const FacilityNode2D* node(std::uint64_t id) const noexcept;
    [[nodiscard]] FacilityStep2D step(std::uint64_t nextTick) noexcept;
    /// Settle explicitly supplied directed, capacity-limited routes. Demands
    /// are served by priority, then storage by node ID. Each pull uses a
    /// lowest-total-resistance available route with stable ID ties; it is a bounded greedy
    /// allocation, not a pressure or globally optimal max-flow solver.
    /// Invalid edges or route budget exhaustion leave nodes/tick unchanged.
    /// Supplied edges are caller-owned and do not advance topologyRevision or
    /// appear in snapshot(); persist/rebuild them with game facility content.
    /// captureTransfers records the exact pull order, including local supply.
    /// Its bounded trace is for carried properties such as stored heat.
    [[nodiscard]] FacilityStep2D stepTransport(std::uint64_t nextTick,
        std::span<const FacilityTransportEdge2D> edges,
        bool captureTransfers = false) noexcept;
    [[nodiscard]] FacilitySnapshot2D snapshot() const;
    /// Validate every node before replacing any live state.
    [[nodiscard]] FacilityError2D restore(const FacilitySnapshot2D& state) noexcept;
    /// Publish a fully staged network without allocation or callbacks.
    void swapState(FacilityNetwork2D& other) noexcept;
    [[nodiscard]] std::uint64_t checksum() const noexcept;
    [[nodiscard]] std::uint64_t tick() const noexcept { return _tick; }
    [[nodiscard]] std::uint64_t topologyRevision() const noexcept {
        return _topologyRevision;
    }

private:
    std::uint32_t _cols = 0, _rows = 0;
    std::uint64_t _tick = 0, _topologyRevision = 0;
    std::vector<FacilityNode2D> _nodes; // Strictly ascending ID.
    [[nodiscard]] bool valid(const FacilityNode2D& node) const noexcept;
};

} // namespace ayt::ay2d

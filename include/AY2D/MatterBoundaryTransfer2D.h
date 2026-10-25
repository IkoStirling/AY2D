#pragma once

#include <AY2D/MatterGrid2D.h>

#include <span>
#include <map>
#include <string>
#include <string_view>

namespace ayt::ay2d {

/// An explicit, directed transfer between two separately owned region grids.
/// firstCell always addresses first and secondCell always addresses second.
/// Heat is an abstract nonnegative amount; it may cross solid endpoints while
/// gas and liquid cannot. The game owns pressure, pumps and link scheduling.
struct MatterBoundaryTransfer2D {
    TileCoord firstCell{}, secondCell{};
    bool firstToSecond = true;
    std::uint32_t gas = 0, liquid = 0;
    std::uint64_t heat = 0;
    bool operator==(const MatterBoundaryTransfer2D& other) const noexcept {
        return firstCell.x == other.firstCell.x
            && firstCell.y == other.firstCell.y
            && secondCell.x == other.secondCell.x
            && secondCell.y == other.secondCell.y
            && firstToSecond == other.firstToSecond
            && gas == other.gas && liquid == other.liquid
            && heat == other.heat;
    }
};

struct MatterBoundaryReport2D {
    MatterError2D error = MatterError2D::None;
    std::uint64_t tick = 0;
    std::uint64_t gasMoved = 0, liquidMoved = 0, heatMoved = 0;
    std::uint32_t changedFirst = 0, changedSecond = 0;
    std::vector<ChunkCoord> dirtyFirst, dirtySecond;
    bool replayed = false;
};

/// A committed cross-region batch. Receipts and both grid snapshots must be
/// saved in the same game-owned payload; the ledger does not write files.
struct MatterBoundaryReceipt2D {
    std::string requestId, firstRegion, secondRegion;
    std::uint64_t tick = 0;
    std::vector<MatterBoundaryTransfer2D> transfers;
    bool operator==(const MatterBoundaryReceipt2D&) const = default;
};

struct MatterBoundaryLedgerSnapshot2D {
    std::uint32_t schema = 1;
    std::vector<MatterBoundaryReceipt2D> receipts;
};

/// Apply at most 256 explicit boundary transfers at a shared tick, usually
/// after each region's local step. Every source, destination and combined
/// per-cell capacity is checked before either grid changes. Failure leaves
/// both grids unchanged. A successful call preserves combined gas, liquid and
/// heat exactly, but does not advance either tick or deduplicate repeat calls.
[[nodiscard]] MatterBoundaryReport2D transferMatterBoundary2D(
    MatterGrid2D& first, MatterGrid2D& second,
    std::span<const MatterBoundaryTransfer2D> transfers) noexcept;

/// Optional one-writer retry guard for cross-region transfers. A request ID
/// identifies exactly one ordered region pair, tick and transfer list. An
/// identical retry is a successful no-op (replayed=true); a changed request
/// fails without modifying either grid. At most 4096 receipts are retained.
class MatterBoundaryLedger2D final {
public:
    [[nodiscard]] MatterBoundaryReport2D applyOnce(
        std::string_view requestId, std::string_view firstRegion,
        std::string_view secondRegion, MatterGrid2D& first,
        MatterGrid2D& second,
        std::span<const MatterBoundaryTransfer2D> transfers) noexcept;
    [[nodiscard]] MatterBoundaryLedgerSnapshot2D snapshot() const;
    /// Reject malformed/duplicate receipts without changing the ledger.
    [[nodiscard]] bool restore(const MatterBoundaryLedgerSnapshot2D& snapshot);
    /// Archive receipts only after every corresponding grid has advanced past
    /// beforeTick and a durable checkpoint includes that newer state.
    void forgetBeforeTick(std::uint64_t beforeTick) noexcept;
    [[nodiscard]] std::size_t receiptCount() const noexcept { return _receipts.size(); }

private:
    std::map<std::string, MatterBoundaryReceipt2D> _receipts;
};

} // namespace ayt::ay2d

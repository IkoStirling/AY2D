#pragma once

#include "AY2D/MixtureFacilityLayoutCheckpoint2D.h"

namespace ayt::ay2d {

/// AYMH v1 wraps one AYML layout checkpoint and the exact stored-heat ledger.
/// All four values share one tick and restore atomically. Directed layouts
/// retain their author-supplied valve edges for traced heat transport. The Host
/// still owns atomic file replacement and external operation receipts.
[[nodiscard]] MixtureFacilityCheckpointStatus2D encodeMixtureFacilityHeatCheckpoint2D(
    const MatterMixture2D& matter, const FacilityNetwork2D& facility,
    const MixtureFacilityLayout2D& layout,
    const MixtureFacilityHeatLedger2D& heatLedger,
    std::vector<std::uint8_t>& out) noexcept;

/// Validate nested layout and thermal ledger, then publish all four owners.
/// A rejected or malformed record leaves every output unchanged.
[[nodiscard]] MixtureFacilityCheckpointStatus2D restoreMixtureFacilityHeatCheckpoint2D(
    std::span<const std::uint8_t> bytes, MatterMixture2D& matter,
    FacilityNetwork2D& facility, MixtureFacilityLayout2D& layout,
    MixtureFacilityHeatLedger2D& heatLedger) noexcept;

} // namespace ayt::ay2d

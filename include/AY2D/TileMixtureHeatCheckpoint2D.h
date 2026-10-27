#pragma once

#include "AY2D/MixtureFacilityHeatCheckpoint2D.h"
#include "AY2D/TileOverlayCheckpoint2D.h"

namespace ayt::ay2d {

enum class TileMixtureHeatCheckpointStatus2D : std::uint8_t {
    Ok, InvalidState, InvalidBytes, UnsupportedVersion, Capacity,
    BaseMismatch, TileConflict
};

/// AYTH version 1 couples one authored-map-relative tile overlay with an AYMH
/// mixture/facility/layout/heat checkpoint. The tile and mixture dimensions
/// must match. All input owners must be quiescent during capture. Failure
/// leaves out unchanged. The Host still owns atomic disk replacement.
[[nodiscard]] TileMixtureHeatCheckpointStatus2D encodeTileMixtureHeatCheckpoint2D(
    const Tilemap& authored, const Tilemap& live,
    const MatterMixture2D& matter, const FacilityNetwork2D& facility,
    const MixtureFacilityLayout2D& layout,
    const MixtureFacilityHeatLedger2D& heatLedger,
    std::vector<std::uint8_t>& out) noexcept;

/// Validate both nested records in private state. The journal must own a fresh
/// copy of authored; one atomic tile batch then publishes all four prepared
/// simulation values without allocation. Any validation failure preserves all
/// live outputs. Successful restore invalidates prior tile consumer tokens.
[[nodiscard]] TileMixtureHeatCheckpointStatus2D restoreTileMixtureHeatCheckpoint2D(
    std::span<const std::uint8_t> bytes, const Tilemap& authored,
    TileEditJournal2D& journal, MatterMixture2D& matter,
    FacilityNetwork2D& facility, MixtureFacilityLayout2D& layout,
    MixtureFacilityHeatLedger2D& heatLedger) noexcept;

} // namespace ayt::ay2d

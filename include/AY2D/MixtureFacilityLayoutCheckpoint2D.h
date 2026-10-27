#pragma once

#include "AY2D/MixtureFacilityCheckpoint2D.h"
#include "AY2D/MixtureFacilityExchange2D.h"

namespace ayt::ay2d {

/// Stable, authored conduit bindings restored with the two simulation owners.
/// Phase rules, membranes and external source/sink receipts remain game data.
struct MixtureFacilityLayout2D {
    TileCoord gravity{0, 1};
    bool directed = false;
    std::vector<MixtureFacilityPort2D> ports;
    std::vector<FacilityTransportEdge2D> edges;
};

/// Versioned checkpoint containing mixture, facility inventory, pump ports and
/// directed valve edges. Validation happens before any owner or layout changes.
/// Output bytes are replaced only on success; the Host owns atomic file commit.
/// At most 4096 ports, 16384 directed edges and 66 MiB of encoded bytes.
[[nodiscard]] MixtureFacilityCheckpointStatus2D encodeMixtureFacilityLayoutCheckpoint2D(
    const MatterMixture2D& matter, const FacilityNetwork2D& facility,
    const MixtureFacilityLayout2D& layout,
    std::vector<std::uint8_t>& out) noexcept;

/// Restore all three values atomically. A bad checksum or truncated record is
/// InvalidBytes; references incompatible with the saved owners are InvalidState.
[[nodiscard]] MixtureFacilityCheckpointStatus2D restoreMixtureFacilityLayoutCheckpoint2D(
    std::span<const std::uint8_t> bytes, MatterMixture2D& matter,
    FacilityNetwork2D& facility, MixtureFacilityLayout2D& layout) noexcept;

} // namespace ayt::ay2d

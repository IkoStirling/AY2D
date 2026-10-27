#pragma once

#include "AY2D/FacilityMatterExchange2D.h"
#include "AY2D/MatterMixture2D.h"

namespace ayt::ay2d {

/// Dedicated conduit endpoint for one authored substance and phase. One
/// resource ID cannot mix substance/phase pairs in one exchange.
struct MixtureFacilityPort2D {
    std::uint64_t nodeId = 0;
    TileCoord cell{};
    std::uint32_t speciesId = 0;
    MatterFacilityChannel2D channel = MatterFacilityChannel2D::Gas;
    MatterFacilityDirection2D direction = MatterFacilityDirection2D::Intake;
    std::uint32_t maxPerTick = 0;
};
struct MixtureFacilityOptions2D {
    TileCoord gravity{0,1};
    std::span<const MixturePhaseRule2D> phaseRules{};
    std::span<const MixtureMembrane2D> membranes{};
    std::span<const MixtureReactionRule2D> reactions{};
    bool directed = false;
    std::span<const FacilityTransportEdge2D> edges{};
    std::int64_t heatPerUnit = 0;
    bool captureTransfers = false; // Opt-in directed source trace.
    MixtureGasFlow2D gasFlow{};
    MixtureHeatAdvection2D heatAdvection{};
};
struct MixtureFacilityResult2D {
    MatterFacilityError2D error = MatterFacilityError2D::None;
    MixtureStep2D matter;
    FacilityStep2D facility;
    std::array<std::uint64_t,kMaximumMatterSpecies2D> intake{},outlet{};
    std::array<std::uint64_t,kMaximumMatterSpecies2D> storedBefore{},storedAfter{};
    std::uint64_t conduitHeatMoved = 0;
    std::int64_t storedHeatBefore = 0, storedHeatAfter = 0;
    std::vector<ChunkCoord> dirtyChunks;
};

/// Thermal energy held by mass in facility storage. Entries are sorted by
/// node ID and exist exactly for nodes with nonzero stored mass. Heat is signed
/// and bounded by stored mass times one million abstract energy units.
struct MixtureFacilityStoredHeat2D {
    std::uint64_t nodeId = 0;
    std::int64_t heat = 0;
    bool operator==(const MixtureFacilityStoredHeat2D&) const = default;
};
struct MixtureFacilityHeatLedger2D {
    std::uint64_t tick = 0;
    std::vector<MixtureFacilityStoredHeat2D> entries;
    bool operator==(const MixtureFacilityHeatLedger2D&) const = default;
};

/// Check tick, exact stored-node coverage, canonical order and per-unit heat
/// bounds against the facility's current inventory. Does not change either.
[[nodiscard]] bool validateMixtureFacilityHeatLedger2D(
    const FacilityNetwork2D& facility,
    const MixtureFacilityHeatLedger2D& heatLedger) noexcept;

/// One owner-thread atomic step across natural multi-substance movement and
/// dedicated facility conduits. Every generated unit must be delivered to an
/// outlet or remain in mapped facility storage of the same species and phase;
/// otherwise neither owner advances. This legacy two-owner entry requires
/// heatPerUnit == 0 with storage; use the three-owner overload below for heat.
/// Cells/ports and optional edges are game-authored and borrowed for this call.
[[nodiscard]] MixtureFacilityResult2D exchangeMixtureFacility2D(
    MatterMixture2D& matter, FacilityNetwork2D& facility,
    std::uint64_t nextTick, std::span<const MixtureFacilityPort2D> ports,
    MixtureFacilityOptions2D options = {}) noexcept;

/// Atomic grid/network/stored-heat step. The incoming heatPerUnit belongs to
/// newly pumped mass; existing inventory retains its own heat. Undirected
/// buses mix by connected component. Directed routes use exact ordered source
/// transfers and distribute each source's energy across its destinations.
/// Failure preserves all three owners. The Host persists the ledger with the
/// same tick as the grid/network and owns file-level atomicity.
[[nodiscard]] MixtureFacilityResult2D exchangeMixtureFacilityWithHeat2D(
    MatterMixture2D& matter, FacilityNetwork2D& facility,
    MixtureFacilityHeatLedger2D& heatLedger, std::uint64_t nextTick,
    std::span<const MixtureFacilityPort2D> ports,
    MixtureFacilityOptions2D options = {}) noexcept;

} // namespace ayt::ay2d

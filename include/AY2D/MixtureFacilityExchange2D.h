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
    bool directed = false;
    std::span<const FacilityTransportEdge2D> edges{};
    std::int64_t heatPerUnit = 0;
};
struct MixtureFacilityResult2D {
    MatterFacilityError2D error = MatterFacilityError2D::None;
    MixtureStep2D matter;
    FacilityStep2D facility;
    std::array<std::uint64_t,kMaximumMatterSpecies2D> intake{},outlet{};
    std::array<std::uint64_t,kMaximumMatterSpecies2D> storedBefore{},storedAfter{};
    std::uint64_t conduitHeatMoved = 0;
    std::vector<ChunkCoord> dirtyChunks;
};

/// One owner-thread atomic step across natural multi-substance movement and
/// dedicated facility conduits. Every generated unit must be delivered to an
/// outlet or remain in mapped facility storage of the same species and phase;
/// otherwise neither owner advances. With storage, heatPerUnit must be zero
/// until a separate stored-heat state is available.
/// Cells/ports and optional edges are game-authored and borrowed for this call.
[[nodiscard]] MixtureFacilityResult2D exchangeMixtureFacility2D(
    MatterMixture2D& matter, FacilityNetwork2D& facility,
    std::uint64_t nextTick, std::span<const MixtureFacilityPort2D> ports,
    MixtureFacilityOptions2D options = {}) noexcept;

} // namespace ayt::ay2d

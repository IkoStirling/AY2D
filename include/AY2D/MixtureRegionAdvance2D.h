#pragma once

#include "AY2D/MatterMixture2D.h"

#include <cstdint>
#include <span>
#include <vector>

namespace ayt::ay2d {

/// One game-owned finite region. desiredTick is the region's simulation
/// target, not an implicit world clock. Higher priority runs first, then ID.
/// Rule spans are borrowed for this synchronous call only.
struct MixtureRegionAdvanceRequest2D {
    std::uint64_t id = 0;
    MatterMixture2D* grid = nullptr;
    std::uint64_t desiredTick = 0;
    std::uint8_t priority = 0;
    TileCoord gravity{0,1};
    std::span<const MixturePhaseRule2D> phaseRules{};
    std::span<const MixtureMembrane2D> membranes{};
    std::span<const MixtureReactionRule2D> reactions{};
    MixtureGasFlow2D gasFlow{};
    MixtureHeatAdvection2D heatAdvection{};
};

struct MixtureRegionAdvanceItem2D {
    std::uint64_t id = 0, fromTick = 0, toTick = 0;
    std::uint32_t steps = 0;
    std::uint64_t changedCells = 0;
    std::vector<ChunkCoord> dirtyChunks;
};

enum class MixtureRegionAdvanceError2D : std::uint8_t {
    None, Invalid, Budget, StepFailed, Capacity
};

struct MixtureRegionAdvanceResult2D {
    MixtureRegionAdvanceError2D error = MixtureRegionAdvanceError2D::None;
    MatterError2D stepError = MatterError2D::None;
    std::uint64_t failingRegionId = 0;
    /// Exact charged cell-ticks for the published batch, not wall time.
    std::uint64_t spentCellTicks = 0;
    std::uint32_t deferredRegions = 0;
    std::vector<MixtureRegionAdvanceItem2D> advanced;
};

/// Deterministically advance up to 256 candidate regions under a bounded
/// cell-tick budget. A region's cost is cols*rows per step. Selected regions
/// are privately simulated and all publish together; any selected step failure
/// leaves every caller grid unchanged. An unselected region remains at its old
/// tick. The game owns desired ticks, region persistence, wake policy and
/// cross-region transfers (which still require matching ticks).
[[nodiscard]] MixtureRegionAdvanceResult2D advanceMixtureRegions2D(
    std::span<const MixtureRegionAdvanceRequest2D> requests,
    std::uint64_t maxCellTicks, std::uint32_t maxStepsPerRegion) noexcept;

} // namespace ayt::ay2d

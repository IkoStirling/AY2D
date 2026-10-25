#pragma once

#include <AY2D/MatterGrid2D.h>

#include <span>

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
};

struct MatterBoundaryReport2D {
    MatterError2D error = MatterError2D::None;
    std::uint64_t tick = 0;
    std::uint64_t gasMoved = 0, liquidMoved = 0, heatMoved = 0;
    std::uint32_t changedFirst = 0, changedSecond = 0;
    std::vector<ChunkCoord> dirtyFirst, dirtySecond;
};

/// Apply at most 256 explicit boundary transfers at a shared tick, usually
/// after each region's local step. Every source, destination and combined
/// per-cell capacity is checked before either grid changes. Failure leaves
/// both grids unchanged. A successful call preserves combined gas, liquid and
/// heat exactly, but does not advance either tick or deduplicate repeat calls.
[[nodiscard]] MatterBoundaryReport2D transferMatterBoundary2D(
    MatterGrid2D& first, MatterGrid2D& second,
    std::span<const MatterBoundaryTransfer2D> transfers) noexcept;

} // namespace ayt::ay2d

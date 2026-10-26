#pragma once

#include "AY2D/MatterMixture2D.h"

namespace ayt::ay2d {

struct MixtureBoundaryTransfer2D {
    bool fromFirst = true;
    TileCoord source{}, destination{};
    std::array<std::uint32_t, kMaximumMatterSpecies2D> gas{}, liquid{};
    std::uint64_t heat = 0;
};
struct MixtureBoundaryReport2D {
    MatterError2D error = MatterError2D::None;
    std::uint64_t tick = 0;
    std::array<std::uint64_t, kMaximumMatterSpecies2D> gasMoved{}, liquidMoved{};
    std::uint64_t heatMoved = 0;
    std::vector<ChunkCoord> firstDirtyChunks, secondDirtyChunks;
};

/// Apply at most 256 authored directed transfers between same-tick regions
/// with identical substance IDs. All endpoints and cumulative capacities are
/// checked on private copies; either both grids publish or neither changes.
/// Duplicate request suppression/persistence belongs to the caller.
[[nodiscard]] MixtureBoundaryReport2D transferMixtureBoundary2D(
    MatterMixture2D& first, MatterMixture2D& second,
    std::span<const MixtureBoundaryTransfer2D> transfers) noexcept;

} // namespace ayt::ay2d

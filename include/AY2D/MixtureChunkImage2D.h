#pragma once

#include "AY2D/MatterMixture2D.h"

#include <array>
#include <span>
#include <vector>

namespace ayt::ay2d {

struct MixtureVisualColor2D {
    std::uint8_t r = 0, g = 0, b = 0, a = 255;
};

/// Exact species table and authored presentation policy for a mixture grid.
/// Colors are straight RGBA; transparent unused pixels stay zero. The heat
/// tint is a view choice, not a simulated temperature or material property.
struct MixtureVisualStyle2D {
    std::array<std::uint32_t,kMaximumMatterSpecies2D> speciesIds{};
    std::array<MixtureVisualColor2D,kMaximumMatterSpecies2D> gas{}, liquid{};
    MixtureVisualColor2D solid{80,80,80,255};
    std::uint32_t opaqueAtMass = 1000;
    std::int64_t hotAtTemperature = 100;
    std::int64_t coldAtTemperature = -100;
    std::uint8_t maximumHeatTint = 64;
};

/// One 32x32 top-row-first RGBA8 texture update. Edge pixels outside the
/// finite grid are transparent. A host may upload rgba to a dynamic texture
/// and draw that texture over the corresponding 32x32 cell rectangle.
struct MixtureChunkImage2D {
    ChunkCoord chunk{};
    std::uint32_t validCols = 0, validRows = 0;
    std::array<std::uint8_t,32 * 32 * 4> rgba{};
};

enum class MixtureVisualError2D : std::uint8_t { None, Invalid, Capacity };

/// Rasterize only requested dirty or newly visible chunks. Coordinates may
/// arrive unsorted, but duplicates are removed and output is row-major.
/// Style IDs must exactly match the grid. Failure preserves the prior output;
/// a successful empty request clears it. This CPU function never uploads GPU
/// resources, so presentation residency remains under the host's budget.
[[nodiscard]] MixtureVisualError2D rasterizeMixtureChunks2D(
    const MatterMixture2D& grid, std::span<const ChunkCoord> chunks,
    const MixtureVisualStyle2D& style,
    std::vector<MixtureChunkImage2D>& out) noexcept;

} // namespace ayt::ay2d

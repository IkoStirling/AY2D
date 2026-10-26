#pragma once

#include "AY2D/MatterGrid2D.h"
#include <array>
#include <span>

namespace ayt::ay2d {

inline constexpr std::size_t kMaximumMatterSpecies2D = 4;

/// A dense cell with up to four authored substances, each with gas and liquid
/// mass. Heat is energy; heatCapacity converts energy to abstract temperature.
struct MixtureCell2D {
    std::array<std::uint32_t, kMaximumMatterSpecies2D> gas{};
    std::array<std::uint32_t, kMaximumMatterSpecies2D> liquid{};
    std::int64_t heat = 0;
    std::uint32_t heatCapacity = 1;
    bool solid = false;
    bool operator==(const MixtureCell2D&) const = default;
};

struct MixturePhaseRule2D {
    std::uint32_t speciesId = 0;
    std::int64_t condenseBelow = 0, evaporateAbove = 0;
    std::uint32_t latentEnergy = 0, maxUnitsPerCell = 0;
};

struct MixtureSnapshot2D {
    std::uint32_t schema = 1, cols = 0, rows = 0, speciesCount = 0;
    std::array<std::uint32_t, kMaximumMatterSpecies2D> speciesIds{};
    std::uint64_t tick = 0;
    std::vector<MixtureCell2D> cells;
};

struct MixtureStep2D {
    MatterError2D error = MatterError2D::None;
    std::uint64_t tick = 0;
    std::array<std::uint64_t, kMaximumMatterSpecies2D> gasMoved{}, liquidMoved{};
    std::array<std::uint64_t, kMaximumMatterSpecies2D> evaporated{}, condensed{};
    std::uint64_t heatMoved = 0;
    std::uint32_t changedCells = 0;
    std::vector<ChunkCoord> dirtyChunks;
};

/// Optional multi-substance CPU kernel. It does not alter MatterGrid2D's
/// single-pair snapshot/wire contract or its boundary/facility adapters.
/// A step proposes flux from the prior cells, bounds transfer by donor mass
/// and destination capacity, then publishes all cells and tick atomically.
class MatterMixture2D {
public:
    static constexpr std::uint32_t kMaxSpecies = 4;
    static constexpr std::uint32_t kMaxHeatCapacity = 1'000'000;

    [[nodiscard]] MatterError2D initialize(std::uint32_t cols, std::uint32_t rows,
                                            std::span<const std::uint32_t> speciesIds) noexcept;
    [[nodiscard]] MatterError2D setCell(TileCoord coord, MixtureCell2D value) noexcept;
    [[nodiscard]] const MixtureCell2D* cell(TileCoord coord) const noexcept;
    /// Rules may be empty (transport only), or exactly one per species in ID
    /// order. Temperatures use integer heat / heatCapacity. All rules and
    /// bounds are checked before mutation; failure preserves every cell/tick.
    [[nodiscard]] MixtureStep2D step(std::uint64_t nextTick, TileCoord gravity,
                                     std::span<const MixturePhaseRule2D> rules = {}) noexcept;
    [[nodiscard]] MixtureSnapshot2D snapshot() const;
    [[nodiscard]] MatterError2D restore(const MixtureSnapshot2D& state) noexcept;
    /// Publish a fully validated candidate without allocation on the same owner.
    void swapState(MatterMixture2D& other) noexcept;
    [[nodiscard]] std::uint64_t checksum() const noexcept;
    [[nodiscard]] std::uint64_t tick() const noexcept { return _tick; }
    [[nodiscard]] std::uint32_t cols() const noexcept { return _cols; }
    [[nodiscard]] std::uint32_t rows() const noexcept { return _rows; }
    [[nodiscard]] std::uint32_t speciesCount() const noexcept { return _speciesCount; }
    /// Stable authored ID at one species slot; zero denotes an invalid slot.
    [[nodiscard]] std::uint32_t speciesIdAt(std::uint32_t slot) const noexcept {
        return slot < _speciesCount ? _speciesIds[slot] : 0;
    }
private:
    std::uint32_t _cols = 0, _rows = 0, _speciesCount = 0;
    std::array<std::uint32_t, kMaximumMatterSpecies2D> _speciesIds{};
    std::uint64_t _tick = 0;
    std::vector<MixtureCell2D> _cells;
    [[nodiscard]] bool inRange(TileCoord coord) const noexcept;
    [[nodiscard]] bool validCell(const MixtureCell2D& cell) const noexcept;
};

} // namespace ayt::ay2d

#pragma once

#include "AY2D/TileCoord.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ayt::ay2d {

/// Abstract conserved units for one gas channel, one liquid channel and
/// thermal energy. Names, thresholds and material properties belong to a
/// game. Solids block mass but conduct thermal energy.
struct MatterCell2D {
    std::uint32_t gas = 0;
    std::uint32_t liquid = 0;
    std::int64_t heat = 0;
    bool solid = false;
    bool operator==(const MatterCell2D&) const = default;
};

struct MatterSnapshot2D {
    std::uint32_t schema = 1;
    std::uint32_t cols = 0, rows = 0;
    std::uint64_t tick = 0;
    std::vector<MatterCell2D> cells;
};

enum class MatterError2D : std::uint8_t {
    None, Invalid, InvalidTick, Capacity, Conservation
};

struct MatterStep2D {
    MatterError2D error = MatterError2D::None;
    std::uint64_t tick = 0;
    std::uint64_t gasMoved = 0, liquidMoved = 0, heatMoved = 0;
    std::uint64_t evaporated = 0, condensed = 0;
    std::uint32_t changedCells = 0;
    std::vector<ChunkCoord> dirtyChunks; // Unique 32x32 chunks, row-major.
};

/// Game-authored abstract phase thresholds in the same heat units as cells.
/// One liquid unit becomes one gas unit by consuming latentHeat; condensation
/// reverses it. The gap between thresholds prevents immediate oscillation.
struct MatterPhaseRule2D {
    std::int64_t condenseBelow = 0;
    std::int64_t evaporateAbove = 0;
    std::uint32_t latentHeat = 0;
    std::uint32_t maxUnitsPerCell = 0;
};

/// Finite, single-owner, integer fixed-step matter field. One step evaluates
/// all neighbor fluxes from the same prior state, then publishes together.
/// Closed boundaries conserve both masses and signed thermal energy exactly.
/// The solver does not use Box2D, wall time, callbacks or floating point.
class MatterGrid2D {
public:
    static constexpr std::uint32_t kMaxDimension = 1024;
    static constexpr std::uint32_t kMaxMass = 1'000'000;
    static constexpr std::int64_t kMaxHeat = 1'000'000'000'000ll;
    static constexpr std::uint32_t kDirtyChunkWidth = 32;

    [[nodiscard]] MatterError2D initialize(std::uint32_t cols,
        std::uint32_t rows) noexcept;
    [[nodiscard]] MatterError2D setCell(TileCoord cell,
        MatterCell2D state) noexcept;
    [[nodiscard]] const MatterCell2D* cell(TileCoord cell) const noexcept;
    /// Gravity is one cardinal cell direction; callers may change it between
    /// steps. Default is increasing row Y in Tilemap coordinates.
    [[nodiscard]] MatterStep2D step(std::uint64_t nextTick,
        TileCoord gravity = {0, 1}) noexcept;
    /// Evaluate transport and phase changes against one candidate grid and
    /// publish together. Conserves total gas+liquid mass and heat plus gas
    /// latent energy; invalid rules or failed steps preserve the prior state.
    [[nodiscard]] MatterStep2D stepWithPhase(std::uint64_t nextTick,
        TileCoord gravity, MatterPhaseRule2D rule) noexcept;
    [[nodiscard]] MatterSnapshot2D snapshot() const;
    /// Complete validation before replacement; failed restore leaves old
    /// state and tick unchanged.
    [[nodiscard]] MatterError2D restore(const MatterSnapshot2D& state) noexcept;
    /// Publish a fully prepared candidate without allocation. Use only on the
    /// same simulation owner after all related external preflight succeeds.
    void swapState(MatterGrid2D& other) noexcept;
    [[nodiscard]] std::uint64_t checksum() const noexcept;
    [[nodiscard]] std::uint64_t tick() const noexcept { return _tick; }
    [[nodiscard]] std::uint32_t cols() const noexcept { return _cols; }
    [[nodiscard]] std::uint32_t rows() const noexcept { return _rows; }

private:
    std::uint32_t _cols = 0, _rows = 0;
    std::uint64_t _tick = 0;
    std::vector<MatterCell2D> _cells;
    [[nodiscard]] bool inRange(TileCoord cell) const noexcept;
    [[nodiscard]] MatterStep2D stepInternal(std::uint64_t nextTick,
        TileCoord gravity, const MatterPhaseRule2D* rule) noexcept;
};

} // namespace ayt::ay2d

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

enum class MixturePhase2D : std::uint8_t { Gas, Liquid };

/// One stoichiometric term. A zero species ID marks an unused trailing slot.
/// Units are mass units per reaction, not a rate or a chemical mole count.
struct MixtureReactionTerm2D {
    std::uint32_t speciesId = 0;
    MixturePhase2D phase = MixturePhase2D::Gas;
    std::uint8_t units = 0;
};

/// At most two inputs and two outputs, with equal total mass (1..4 units).
/// Terms on each side are sorted by species ID then phase, without duplicates.
/// Rule IDs are strictly increasing in a step; earlier rules may feed later
/// rules in that step. heatPerReaction is declared external chemical energy.
struct MixtureReactionRule2D {
    std::uint32_t id = 0;
    std::array<MixtureReactionTerm2D, 2> inputs{}, outputs{};
    std::uint32_t maxReactionsPerCell = 0;
    std::int64_t heatPerReaction = 0;
};

/// Override one adjacent natural-flow edge, oriented from west/north a to
/// east/south b. Unlisted edges stay fully open. Capacities apply separately
/// to each species and channel in each direction; heat conductance is in
/// thousandths of the normal edge flux. This is not a pressure solver.
struct MixtureMembrane2D {
    TileCoord a{}, b{};
    std::uint32_t gasAB = MatterGrid2D::kMaxMass;
    std::uint32_t gasBA = MatterGrid2D::kMaxMass;
    std::uint32_t liquidAB = MatterGrid2D::kMaxMass;
    std::uint32_t liquidBA = MatterGrid2D::kMaxMass;
    std::uint16_t heatPermille = 1000;
};

/// Optional abstract gas-density transport. The total gas mass in each cell
/// is a pressure proxy; bulk flow carries the donor's species composition,
/// while diffusion follows each species' own gradient. Both rates are in
/// thousandths of the kernel's 1/8 edge flux. This is not ideal-gas physics.
/// Defaults reproduce the historical diffusion-only step exactly.
struct MixtureGasFlow2D {
    std::uint16_t bulkPermille = 0;
    std::uint16_t diffusionPermille = 1000;
};

/// Optional heat carried by actual gas/liquid transfer. Each source cell's
/// old heat is apportioned against its old total fluid mass, so simultaneous
/// inflow cannot be re-exported during the same tick. Conductive heat still
/// uses the existing edge rule; zero retains historical behavior.
struct MixtureHeatAdvection2D {
    std::uint16_t permille = 0;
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
    /// Ordered like the supplied reactions; summed chemical energy excludes
    /// the internal latent-heat adjustment when phase rules are supplied.
    std::array<std::uint64_t, 16> reacted{};
    std::array<std::int64_t, kMaximumMatterSpecies2D> speciesDelta{};
    std::int64_t reactionHeat = 0;
    /// Absolute conductive plus optional advective heat crossing cell edges.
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
    static constexpr std::uint32_t kMaxReactions = 16;
    static constexpr std::uint32_t kMaxHeatCapacity = 1'000'000;

    [[nodiscard]] MatterError2D initialize(std::uint32_t cols, std::uint32_t rows,
                                            std::span<const std::uint32_t> speciesIds) noexcept;
    [[nodiscard]] MatterError2D setCell(TileCoord coord, MixtureCell2D value) noexcept;
    [[nodiscard]] const MixtureCell2D* cell(TileCoord coord) const noexcept;
    /// Rules may be empty (transport only), or exactly one per species in ID
    /// order. Temperatures use integer heat / heatCapacity. All rules and
    /// bounds are checked before mutation; failure preserves every cell/tick.
    /// Conduction caps each transfer at available signed heat storage in both cells.
    /// Optional membranes bound directional flow on authored adjacent edges.
    /// Optional reactions run after transport and phase change, in ascending
    /// ID order on each non-solid cell. Their mass and heat accounting is part
    /// of this same atomic tick. Optional gasFlow adds composition-carrying
    /// total-density transport before the existing per-species diffusion;
    /// both rates are validated and the default preserves historical behavior.
    /// Optional heatAdvection carries a bounded share of the source's old
    /// heat with actual mass moved, independently of conductive heat.
    /// Rules are borrowed for the call only.
    [[nodiscard]] MixtureStep2D step(std::uint64_t nextTick, TileCoord gravity,
                                     std::span<const MixturePhaseRule2D> rules = {},
                                     std::span<const MixtureMembrane2D> membranes = {},
                                     std::span<const MixtureReactionRule2D> reactions = {},
                                     MixtureGasFlow2D gasFlow = {},
                                     MixtureHeatAdvection2D heatAdvection = {}) noexcept;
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

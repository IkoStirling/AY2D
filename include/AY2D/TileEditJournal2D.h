#pragma once

#include "AY2D/TileCoord.h"
#include "AY2D/Tilemap.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ayt::ay2d {

/// Optimistic replacement of one cell. An expected old ID prevents stale
/// authoring or gameplay commands from silently overwriting newer edits.
struct TileEdit2D {
    TileCoord cell;
    std::uint32_t expected = 0;
    std::uint32_t replacement = 0;
};

struct TileEditToken2D {
    std::uint64_t generation = 0;
    std::uint64_t revision = 0;
    bool operator==(const TileEditToken2D&) const = default;
};

enum class TileEditStatus2D : std::uint8_t {
    Ok, Invalid, Conflict, Capacity, ExternalMutation, FullRefresh
};

struct TileEditChanges2D {
    TileEditStatus2D status = TileEditStatus2D::Ok;
    TileEditToken2D current;
    std::vector<ChunkCoord> chunks;
};

/// Single-owner finite Tilemap edit authority. One successful batch advances
/// one revision and records 32x32 dirty chunks for render/collision/navigation
/// consumers. The Tilemap must outlive this journal. Do not mutate tile IDs,
/// dimensions or packing outside this API while it is attached. Ordinary
/// Tilemap mutators are detected through counters; direct writes to the public
/// storage vectors cannot be detected and violate this ownership contract.
/// Detected external mutation requires resetBaseline and full consumer refresh.
/// Tilemap collision-flag metadata and chunk-source IO have separate owners.
class TileEditJournal2D {
public:
    static constexpr std::uint32_t kChunkWidth = 32;
    static constexpr std::size_t kMaxEdits = 4096;
    static constexpr std::size_t kHistoryRevisions = 64;

    explicit TileEditJournal2D(Tilemap& tilemap) noexcept;
    TileEditJournal2D(const TileEditJournal2D&) = delete;
    TileEditJournal2D& operator=(const TileEditJournal2D&) = delete;
    [[nodiscard]] TileEditToken2D token() const noexcept { return {_generation, _revision}; }
    [[nodiscard]] std::uint32_t cols() const noexcept { return _cols; }
    [[nodiscard]] std::uint32_t rows() const noexcept { return _rows; }
    /// Borrow the current map for read-only validation at a quiescent boundary.
    [[nodiscard]] const Tilemap& tilemap() const noexcept { return *_tilemap; }
    /// Atomic on validation/allocation failure. Empty or unchanged edits are
    /// successful no-ops. Duplicate cells and stale expected IDs are rejected.
    [[nodiscard]] TileEditStatus2D apply(TileEditToken2D expected,
        const std::vector<TileEdit2D>& edits) noexcept;
    /// Returns unique dirty chunks since the supplied token. FullRefresh means
    /// the generation changed or the bounded history no longer covers it.
    [[nodiscard]] TileEditChanges2D changesSince(TileEditToken2D since) const;
    /// Bind the current Tilemap contents as a new generation after a deliberate
    /// resize/reload or external mutation. Consumers must fully refresh.
    [[nodiscard]] bool resetBaseline() noexcept;

private:
    struct Batch {
        std::uint64_t revision = 0;
        std::vector<ChunkCoord> chunks;
    };
    Tilemap* _tilemap;
    std::uint64_t _generation = 1;
    std::uint64_t _revision = 0;
    std::uint64_t _observedMutations = 0;
    std::uint32_t _cols = 0, _rows = 0, _defaultTileId = 0;
    TileIdPackMode _mode = TileIdPackMode::Narrow16;
    std::array<Batch, kHistoryRevisions> _history{};
    std::size_t _head = 0, _count = 0;
    [[nodiscard]] bool unchangedOutsideJournal() const noexcept;
    void captureBaseline() noexcept;
};

} // namespace ayt::ay2d

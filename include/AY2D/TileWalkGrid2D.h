#pragma once

#include "AY2D/TileCollision.h"
#include "AY2D/TileEditJournal2D.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ayt::ay2d {

enum class TileWalkStatus2D : std::uint8_t {
    Ok, Invalid, Capacity, ExternalMutation, Stale, NoPath, BudgetExceeded
};

/// Bounded four-neighbor, unit-cost navigation over one exclusively edited
/// Tilemap. This is a cell route, not a character controller or jump planner.
/// The journal and its Tilemap must outlive this cache. Rebuild explicitly
/// after changing the Tilemap collision flag table without editing tile IDs.
class TileWalkGrid2D {
public:
    static constexpr std::size_t kMaxCells = 1024u * 1024u;

    /// Replace the cached mask atomically. Empty/None are never blockers;
    /// choose game-specific flags such as Solid or Solid|Hazard explicitly.
    /// Fails without modifying an existing cache. Call at a quiescent boundary.
    [[nodiscard]] TileWalkStatus2D build(const TileEditJournal2D& journal,
        CollisionFlags blockerMask = CollisionFlags::Solid) noexcept;

    /// Refresh only journal-dirty 32x32 chunks. Lost history or a new journal
    /// generation triggers a full rebuild. Failure leaves the cache unchanged.
    [[nodiscard]] TileWalkStatus2D sync(const TileEditJournal2D& journal) noexcept;

    /// Shortest cardinal route including start and goal. Neighbors are visited
    /// left, up, right, down for a stable tie break. maxVisited bounds search
    /// work to 1..kMaxCells; failure preserves out. Refuses stale snapshots.
    [[nodiscard]] TileWalkStatus2D findPath(const TileEditJournal2D& journal,
        TileCoord start, TileCoord goal, std::size_t maxVisited,
        std::vector<TileCoord>& out) const noexcept;

    [[nodiscard]] TileEditToken2D token() const noexcept { return _token; }
    [[nodiscard]] std::uint32_t cols() const noexcept { return _cols; }
    [[nodiscard]] std::uint32_t rows() const noexcept { return _rows; }

private:
    const TileEditJournal2D* _journal = nullptr;
    TileEditToken2D _token{};
    CollisionFlags _mask = CollisionFlags::Solid;
    std::uint32_t _cols = 0, _rows = 0;
    std::vector<std::uint8_t> _blocked;
};

} // namespace ayt::ay2d

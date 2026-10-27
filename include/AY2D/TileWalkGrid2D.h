#pragma once

#include "AY2D/TileCollision.h"
#include "AY2D/TileEditJournal2D.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace ayt::ay2d {

enum class TileWalkStatus2D : std::uint8_t {
    Ok, Invalid, Capacity, ExternalMutation, Stale, NoPath, BudgetExceeded
};

/// Axis-aligned occupied cells relative to the route's top-left anchor.
struct TileWalkFootprint2D {
    std::uint8_t width = 1;
    std::uint8_t height = 1;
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

    /// Plan the top-left anchor for a 1..16 by 1..16 tile footprint with
    /// up to 4096 temporary blocked cells. The temporary cells are a read-only
    /// per-query overlay; exclude the moving actor's own occupied cells.
    /// An anchor is passable only when its entire footprint fits the map and
    /// misses both static and temporary blockers. Failure preserves out.
    [[nodiscard]] TileWalkStatus2D findPathForFootprint(
        const TileEditJournal2D& journal, TileCoord start, TileCoord goal,
        TileWalkFootprint2D footprint, std::span<const TileCoord> temporaryBlocked,
        std::size_t maxVisited, std::vector<TileCoord>& out) const noexcept;

    [[nodiscard]] TileEditToken2D token() const noexcept { return _token; }
    [[nodiscard]] std::uint32_t cols() const noexcept { return _cols; }
    [[nodiscard]] std::uint32_t rows() const noexcept { return _rows; }

private:
    [[nodiscard]] TileWalkStatus2D currentStatus(
        const TileEditJournal2D& journal) const;
    [[nodiscard]] static TileWalkStatus2D route(
        const std::vector<std::uint8_t>& blocked,
        std::uint32_t cols, std::uint32_t rows, TileCoord start, TileCoord goal,
        std::size_t maxVisited, std::vector<TileCoord>& out);
    const TileEditJournal2D* _journal = nullptr;
    TileEditToken2D _token{};
    CollisionFlags _mask = CollisionFlags::Solid;
    std::uint32_t _cols = 0, _rows = 0;
    std::vector<std::uint8_t> _blocked;
};

} // namespace ayt::ay2d

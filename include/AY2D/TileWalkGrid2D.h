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

/// A reusable, versioned route. It records passability at planning time;
/// validation may accept a later tile revision when the remaining cells stay
/// clear. The game still owns movement and decides when to seek a better route.
struct TileWalkPlan2D {
    TileEditToken2D token{};
    TileWalkFootprint2D footprint{};
    std::vector<TileCoord> cells;
};

/// Entering cost for one otherwise passable cell. Unlisted cells cost one.
struct TileWalkCellCost2D {
    TileCoord cell{};
    std::uint8_t enteringCost = 1;
};

/// Bounded four-neighbor, unit-cost navigation over one exclusively edited
/// Tilemap. This is a cell route, not a character controller or jump planner.
/// The journal and its Tilemap must outlive this cache. Rebuild explicitly
/// after changing the Tilemap collision flag table without editing tile IDs.
class TileWalkGrid2D {
public:
    static constexpr std::size_t kMaxCells = 1024u * 1024u;
    static constexpr std::size_t kMaxPlanCells = 4096;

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

    /// Create a bounded route receipt without changing out on failure. A
    /// successful plan has at most 4096 anchors and records this grid token.
    [[nodiscard]] TileWalkStatus2D planPathForFootprint(
        const TileEditJournal2D& journal, TileCoord start, TileCoord goal,
        TileWalkFootprint2D footprint, std::span<const TileCoord> temporaryBlocked,
        std::size_t maxVisited, TileWalkPlan2D& out) const noexcept;

    /// After sync, recheck a saved route from its current waypoint onward.
    /// A later revision may remain valid, but a new generation is stale.
    /// Temporary blockers are supplied afresh; they are never persisted.
    /// Ok updates validatedToken; every failure preserves it and the plan.
    [[nodiscard]] TileWalkStatus2D validateRemainingPath(
        const TileEditJournal2D& journal, const TileWalkPlan2D& plan,
        std::size_t fromWaypoint, std::span<const TileCoord> temporaryBlocked,
        TileEditToken2D& validatedToken) const noexcept;

    /// Minimum total entering cost for a one-cell actor; the start costs zero.
    /// Up to 4096 distinct cell overrides may assign cost 1..255, with up to
    /// 4096 query-local temporary blockers. Equal-cost ties use row-major
    /// frontier order and then left/up/right/down neighbor order. maxVisited
    /// bounds settled cells; failure preserves both out and totalCost.
    [[nodiscard]] TileWalkStatus2D findLeastCostPath(
        const TileEditJournal2D& journal, TileCoord start, TileCoord goal,
        std::span<const TileWalkCellCost2D> costOverrides,
        std::span<const TileCoord> temporaryBlocked, std::size_t maxVisited,
        std::vector<TileCoord>& out, std::uint64_t& totalCost) const noexcept;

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

/// Project 1..4096 cell anchors to world-space footprint centers using the
/// same Tilemap origin and tile size as collision. This only prepares movement
/// targets; the caller owns actual motion and arrival checks. Failure preserves
/// out. Every footprint must fit inside the map.
[[nodiscard]] TileWalkStatus2D projectTileWalkAnchors2D(
    const Tilemap& map, std::span<const TileCoord> anchors,
    TileWalkFootprint2D footprint,
    std::vector<ayt::math::FVector2>& out) noexcept;

} // namespace ayt::ay2d

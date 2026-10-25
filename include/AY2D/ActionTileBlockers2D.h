#pragma once

#include <AY2D/ActionClip2D.h>
#include <AY2D/TilemapCollisionAdapter.h>

namespace ayt::ay2d {

/// Preview one ordinary action tick and gather static tile AABBs touched by
/// the actual owner path for stepPath/stepSwept. Only cells matching mask are
/// returned, in tile row/column order. The current frame shape and facing
/// are held throughout the tick, matching ActionRuntime2D's sweep contract.
/// At most 256 cells are accepted; malformed paths, unavailable maps and
/// over-budget queries fail without changing runtime or out. The caller owns
/// the Tilemap/query lifetime and must avoid edits between collection and step.
[[nodiscard]] bool collectActionTileBlockers2D(
    const ActionRuntime2D& runtime, std::uint64_t tick,
    const ActionInput2D& input,
    const std::vector<ActionPathPoint2D>& ownerPath,
    const TilemapCollisionQueryAdapter& tiles,
    std::vector<ActionBox2D>& out,
    CollisionFlags mask = CollisionFlags::Solid);

} // namespace ayt::ay2d

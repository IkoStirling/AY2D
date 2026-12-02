#pragma once

#include <AY2D/ActionClip2D.h>
#include <AYEntity/DeterministicAttack2D.h>

namespace ayt::ay2d {

/// A strict, authoring-time conversion into the registered deterministic attack policy.
/// Only one unchanging hit box in one contiguous active window is supported.
/// Frames may change UVs. Events, hurt boxes, invulnerability, cancel windows,
/// hit-window resets, motion and looping are rejected because DetAttack2D
/// does not execute those semantics.
/// The target table is the explicit sorted Vitality whitelist, not discovered by a query.
/// On failure, out is unchanged. The host installs the resulting owner in
/// DetAttack2DConfig before sealing the Session; the clip itself is never ticked
/// beside DetAttack2D as a second combat authority.
[[nodiscard]] bool compileDetAttackOwner2D(
    const ActionClip2D& clip, entity::SimEntityId owner,
    const std::vector<entity::DetAttackTarget2D>& targets,
    entity::DetAttackOwner2D& out);

} // namespace ayt::ay2d

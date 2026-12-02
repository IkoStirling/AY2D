#include <AY2D/DeterministicActionClipBridge2D.h>

#include <bit>
#include <cmath>
#include <limits>

namespace ayt::ay2d {
namespace {
bool sameBox(const ActionBox2D& a, const ActionBox2D& b) noexcept {
    return std::bit_cast<std::uint32_t>(a.minX) == std::bit_cast<std::uint32_t>(b.minX)
        && std::bit_cast<std::uint32_t>(a.minY) == std::bit_cast<std::uint32_t>(b.minY)
        && std::bit_cast<std::uint32_t>(a.maxX) == std::bit_cast<std::uint32_t>(b.maxX)
        && std::bit_cast<std::uint32_t>(a.maxY) == std::bit_cast<std::uint32_t>(b.maxY);
}
}

bool compileDetAttackOwner2D(const ActionClip2D& clip, entity::SimEntityId owner,
                             const std::vector<entity::DetAttackTarget2D>& targets,
                             entity::DetAttackOwner2D& out) {
    if (!owner || clip.loop || clip.name.empty() || clip.name.size() > 64
        || clip.frames.empty() || clip.frames.size() > 256
        || targets.empty() || targets.size() > entity::kDetAttack2DMaxTargets) return false;
    entity::SimEntityId previous = 0;
    for (const auto& target : targets) {
        if (!target.actor || target.actor <= previous || target.actor == owner
            || !target.permission || !target.amount) return false;
        previous = target.actor;
    }
    std::uint32_t warmup = 0, active = 0, recovery = 0;
    enum class Phase { Warmup, Active, Recovery } phase = Phase::Warmup;
    ActionBox2D shape{};
    for (const auto& frame : clip.frames) {
        const auto& uv = frame.uv;
        if (!frame.durationTicks || frame.durationTicks > 65535
            || !std::isfinite(uv.minX) || !std::isfinite(uv.minY)
            || !std::isfinite(uv.maxX) || !std::isfinite(uv.maxY)
            || uv.minX < 0.0f || uv.minY < 0.0f || uv.maxX > 1.0f || uv.maxY > 1.0f
            || uv.minX >= uv.maxX || uv.minY >= uv.maxY
            || !frame.enterEvents.empty() || !frame.hurtBoxes.empty()
            || frame.resetHitsOnEnter || frame.motionX != 0.0f || frame.motionY != 0.0f
            || frame.invulnerable || frame.cancelable || frame.hitBoxes.size() > 1) return false;
        if (!frame.hitBoxes.empty()) {
            const auto& box = frame.hitBoxes.front();
            if (!std::isfinite(box.minX) || !std::isfinite(box.minY)
                || !std::isfinite(box.maxX) || !std::isfinite(box.maxY)
                || box.minX >= box.maxX || box.minY >= box.maxY
                || phase == Phase::Recovery) return false;
            if (phase == Phase::Warmup) { shape = box; phase = Phase::Active; }
            else if (!sameBox(shape, box)) return false;
            if (active > 65535 - frame.durationTicks) return false;
            active += frame.durationTicks;
        } else if (phase == Phase::Warmup) {
            if (warmup > 65535 - frame.durationTicks) return false;
            warmup += frame.durationTicks;
        } else {
            phase = Phase::Recovery;
            if (recovery > 65535 - frame.durationTicks) return false;
            recovery += frame.durationTicks;
        }
    }
    if (!active || std::uint64_t{warmup} + active + recovery > 65535) return false;
    using D = math::DetFloat32;
    const D minX = D::fromFloat(shape.minX), minY = D::fromFloat(shape.minY);
    const D maxX = D::fromFloat(shape.maxX), maxY = D::fromFloat(shape.maxY);
    const D half = D::fromBits(0x3f000000u);
    const math::DetVec2 extent{(maxX - minX) * half, (maxY - minY) * half};
    const math::DetVec2 offset{(minX + maxX) * half, (minY + maxY) * half};
    if (!extent.isFinite() || !offset.isFinite() || extent.x <= D{} || extent.y <= D{}) return false;
    entity::DetAttackOwner2D candidate;
    candidate.actor = owner;
    candidate.halfExtent = extent;
    candidate.offset = offset;
    candidate.warmupTicks = warmup;
    candidate.activeTicks = active;
    candidate.recoveryTicks = recovery;
    candidate.targets = targets;
    out = std::move(candidate);
    return true;
}
} // namespace ayt::ay2d

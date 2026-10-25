#include "AY2D/ActionClip2D.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>

namespace ayt::ay2d {
namespace {

bool finiteBox(const ActionBox2D& box) noexcept {
    return std::isfinite(box.minX) && std::isfinite(box.minY)
        && std::isfinite(box.maxX) && std::isfinite(box.maxY)
        && box.minX < box.maxX && box.minY < box.maxY;
}

bool validUv(const ActionBox2D& uv) noexcept {
    return finiteBox(uv) && uv.minX >= 0.0f && uv.minY >= 0.0f
        && uv.maxX <= 1.0f && uv.maxY <= 1.0f;
}

bool overlaps(const ActionBox2D& a, const ActionBox2D& b) noexcept {
    return a.minX < b.maxX && b.minX < a.maxX
        && a.minY < b.maxY && b.minY < a.maxY;
}

std::optional<double> sweptContact(const ActionBox2D& start, double dx, double dy,
                                   const ActionBox2D& target) noexcept {
    double enter = 0.0, leave = 1.0;
    const auto axis = [&](double min, double max, double targetMin,
                          double targetMax, double delta) {
        if (delta == 0.0) return min < targetMax && targetMin < max;
        const double first = (targetMin - max) / delta;
        const double last = (targetMax - min) / delta;
        enter = std::max(enter, std::min(first, last));
        leave = std::min(leave, std::max(first, last));
        return enter < leave;
    };
    if (axis(start.minX, start.maxX, target.minX, target.maxX, dx)
        && axis(start.minY, start.maxY, target.minY, target.maxY, dy)
        && enter < leave) return enter;
    return std::nullopt;
}

bool validBlockers(std::span<const ActionBox2D> blockers) noexcept {
    return blockers.size() <= 256
        && std::all_of(blockers.begin(), blockers.end(), finiteBox);
}

ActionBox2D worldBox(const ActionBox2D& box, float x, float y, bool right) noexcept {
    const float minX = right ? box.minX : -box.maxX;
    const float maxX = right ? box.maxX : -box.minX;
    return {x + minX, y + box.minY, x + maxX, y + box.maxY};
}

bool sortedUnique(const std::vector<std::uint64_t>& ids) noexcept {
    return std::adjacent_find(ids.begin(), ids.end(), std::greater_equal<std::uint64_t>()) == ids.end();
}

bool validPath(const std::vector<ActionPathPoint2D>& path) noexcept {
    if (path.size() < 2 || path.size() > 33
        || path.front().t != 0.0f || path.back().t != 1.0f) return false;
    float previous = -1.0f;
    for (const auto& point : path) {
        if (!std::isfinite(point.t) || point.t <= previous
            || !std::isfinite(point.position.x)
            || !std::isfinite(point.position.y)) return false;
        previous = point.t;
    }
    return true;
}

bool validMovingBlockers(std::span<const ActionMovingBlocker2D> movingBlockers,
                        std::size_t staticCount) noexcept {
    return staticCount + movingBlockers.size() <= 256
        && std::all_of(movingBlockers.begin(), movingBlockers.end(),
            [](const ActionMovingBlocker2D& blocker) {
                return finiteBox(blocker.worldBox) && validPath(blocker.path);
            });
}

ActionPosition2D positionAt(const std::vector<ActionPathPoint2D>& path,
                            float time) noexcept {
    if (time <= 0.0f) return path.front().position;
    if (time >= 1.0f) return path.back().position;
    const auto upper = std::upper_bound(path.begin(), path.end(), time,
        [](float value, const ActionPathPoint2D& point) {
            return value < point.t;
        });
    const auto& end = *upper;
    const auto& start = *(upper - 1);
    const double fraction = (static_cast<double>(time) - start.t)
        / (static_cast<double>(end.t) - start.t);
    return {static_cast<float>(start.position.x
                + (static_cast<double>(end.position.x) - start.position.x)
                    * fraction),
            static_cast<float>(start.position.y
                + (static_cast<double>(end.position.y) - start.position.y)
                    * fraction)};
}

bool translatedBox(const ActionBox2D& box, double dx, double dy,
                   ActionBox2D& out) noexcept {
    out = {static_cast<float>(static_cast<double>(box.minX) + dx),
           static_cast<float>(static_cast<double>(box.minY) + dy),
           static_cast<float>(static_cast<double>(box.maxX) + dx),
           static_cast<float>(static_cast<double>(box.maxY) + dy)};
    return finiteBox(out);
}

bool validTargets(const std::vector<ActionTarget2D>& targets) noexcept {
    if (targets.size() > 4096) return false;
    std::uint64_t previousId = 0;
    for (const auto& target : targets) {
        if (target.id <= previousId || target.worldHurtBoxes.size() > 32) return false;
        previousId = target.id;
        if (target.movement && (!std::isfinite(target.movement->x)
            || !std::isfinite(target.movement->y))) return false;
        if (!target.path.empty()
            && (target.movement || !validPath(target.path))) return false;
        for (const auto& box : target.worldHurtBoxes) {
            if (!finiteBox(box)) return false;
            if (target.movement) {
                const ActionBox2D previous{
                    static_cast<float>(static_cast<double>(box.minX) - target.movement->x),
                    static_cast<float>(static_cast<double>(box.minY) - target.movement->y),
                    static_cast<float>(static_cast<double>(box.maxX) - target.movement->x),
                    static_cast<float>(static_cast<double>(box.maxY) - target.movement->y)};
                if (!finiteBox(previous)) return false;
            }
        }
    }
    return true;
}

std::uint64_t fingerprint(const ActionLibrary2D& library) noexcept {
    std::uint64_t hash = 14695981039346656037ull;
    const auto byte = [&](std::uint8_t value) {
        hash = (hash ^ value) * 1099511628211ull;
    };
    const auto word = [&](std::uint64_t value) {
        for (unsigned i = 0; i < 8; ++i)
            byte(static_cast<std::uint8_t>(value >> (i * 8)));
    };
    const auto box = [&](const ActionBox2D& value) {
        word(std::bit_cast<std::uint32_t>(value.minX));
        word(std::bit_cast<std::uint32_t>(value.minY));
        word(std::bit_cast<std::uint32_t>(value.maxX));
        word(std::bit_cast<std::uint32_t>(value.maxY));
    };
    word(library.clips.size());
    for (const auto& clip : library.clips) {
        word(clip.name.size());
        for (const auto c : clip.name) byte(static_cast<std::uint8_t>(c));
        byte(clip.loop);
        word(clip.frames.size());
        for (const auto& frame : clip.frames) {
            box(frame.uv);
            word(frame.durationTicks);
            byte(frame.invulnerable);
            byte(frame.cancelable);
            word(frame.enterEvents.size());
            for (const auto event : frame.enterEvents) word(event);
            word(frame.hitBoxes.size());
            for (const auto& hit : frame.hitBoxes) box(hit);
            word(frame.hurtBoxes.size());
            for (const auto& hurt : frame.hurtBoxes) box(hurt);
            // Keep the original fingerprint for libraries with no motion.
            if (frame.motionX != 0.0f || frame.motionY != 0.0f) {
                word(0x6d6f74696f6e3275ull);
                word(std::bit_cast<std::uint32_t>(frame.motionX));
                word(std::bit_cast<std::uint32_t>(frame.motionY));
            }
            if (frame.resetHitsOnEnter)
                word(0x6869747265736574ull);
        }
    }
    return hash;
}

} // namespace

bool ActionLibrary2D::valid() const noexcept {
    if (clips.empty() || clips.size() > 64) return false;
    for (std::size_t ci = 0; ci < clips.size(); ++ci) {
        const auto& clip = clips[ci];
        if (clip.name.empty() || clip.name.size() > 64 || clip.frames.empty()
            || clip.frames.size() > 256) return false;
        for (std::size_t previous = 0; previous < ci; ++previous) {
            if (clips[previous].name == clip.name) return false;
        }
        std::uint64_t totalTicks = 0;
        for (const auto& frame : clip.frames) {
            totalTicks += frame.durationTicks;
            if (frame.durationTicks == 0 || totalTicks > 65535 || !validUv(frame.uv)
                || frame.enterEvents.size() > 32 || frame.hitBoxes.size() > 32
                || frame.hurtBoxes.size() > 32
                || !std::isfinite(frame.motionX) || !std::isfinite(frame.motionY)
                || std::abs(frame.motionX) > 4096.0f
                || std::abs(frame.motionY) > 4096.0f) return false;
            for (const auto event : frame.enterEvents) if (event == 0) return false;
            for (const auto& box : frame.hitBoxes) if (!finiteBox(box)) return false;
            for (const auto& box : frame.hurtBoxes) if (!finiteBox(box)) return false;
        }
    }
    return true;
}

std::uint32_t ActionLibrary2D::find(const std::string& name) const noexcept {
    for (std::uint32_t i = 0; i < clips.size(); ++i) {
        if (clips[i].name == name) return i;
    }
    return kInvalidActionClip2D;
}

ActionRuntime2D::ActionRuntime2D(const ActionLibrary2D& library,
                                 std::uint32_t inputBufferTicks)
    : library_(&library), libraryValid_(library.valid()),
      libraryFingerprint_(libraryValid_ ? fingerprint(library) : 0),
      bufferTicks_(inputBufferTicks) {
    reset();
}

void ActionRuntime2D::reset() noexcept {
    state_ = {};
    state_.contentFingerprint = libraryFingerprint_;
}

bool ActionRuntime2D::restore(const ActionState2D& restored) {
    if (!libraryValid_ || restored.nextTick == UINT64_MAX
        || restored.contentFingerprint != libraryFingerprint_
        || restored.cycle == UINT64_MAX || restored.hitTargets.size() > 4096
        || !sortedUnique(restored.hitTargets)
        || (!restored.hitTargets.empty() && restored.hitTargets.front() == 0)) return false;
    if (restored.activeClip == kInvalidActionClip2D) {
        if (restored.frame != 0 || restored.elapsedInFrame != 0
            || restored.hitWindow != 0 || !restored.hitTargets.empty()) return false;
    } else {
        if (restored.activeClip >= library_->clips.size()) return false;
        const auto& frames = library_->clips[restored.activeClip].frames;
        if (restored.frame >= frames.size()
            || restored.elapsedInFrame > frames[restored.frame].durationTicks) return false;
        std::uint32_t expectedWindow = 0;
        for (std::size_t i = 0; i <= restored.frame; ++i)
            if (frames[i].resetHitsOnEnter) ++expectedWindow;
        if (restored.hitWindow != expectedWindow) return false;
    }
    if (restored.pendingClip != kInvalidActionClip2D
        && restored.pendingClip >= library_->clips.size()) return false;
    if (restored.pendingClip == kInvalidActionClip2D
        && restored.pendingExpiresBefore != 0) return false;
    state_ = restored;
    return true;
}

bool ActionRuntime2D::step(std::uint64_t tick, const ActionInput2D& input,
                           float ownerX, float ownerY,
                           const std::vector<ActionTarget2D>& targets,
                           ActionStep2D& out) {
    if (!libraryValid_ || tick != state_.nextTick
        || tick == UINT64_MAX || !validTargets(targets)
        || !std::isfinite(ownerX) || !std::isfinite(ownerY)) return false;
    const auto requested = input.requestedClip.empty()
        ? kInvalidActionClip2D : library_->find(input.requestedClip);
    if (!input.requestedClip.empty() && requested == kInvalidActionClip2D) return false;
    ActionState2D next = state_;
    ActionStep2D result;
    bool entered = false;
    if (next.pendingClip != kInvalidActionClip2D && tick >= next.pendingExpiresBefore) {
        next.pendingClip = kInvalidActionClip2D;
        next.pendingFacingRight = true;
        next.pendingExpiresBefore = 0;
    }
    if (!input.interrupt && next.activeClip != kInvalidActionClip2D) {
        const auto& clip = library_->clips[next.activeClip];
        if (next.elapsedInFrame >= clip.frames[next.frame].durationTicks) {
            next.elapsedInFrame = 0;
            ++next.frame;
            entered = true;
            if (next.frame >= clip.frames.size()) {
                if (clip.loop) {
                    next.frame = 0;
                    if (next.cycle == UINT64_MAX - 1) return false;
                    ++next.cycle;
                    next.hitWindow = 0;
                    next.hitTargets.clear();
                } else {
                    next.activeClip = kInvalidActionClip2D;
                    next.frame = 0;
                    next.hitWindow = 0;
                    entered = false;
                    next.hitTargets.clear();
                }
            }
        }
    }
    auto start = [&](std::uint32_t index, bool facingRight) {
        if (next.cycle == UINT64_MAX - 1) return false;
        next.activeClip = index;
        next.frame = 0;
        next.elapsedInFrame = 0;
        next.facingRight = facingRight;
        next.hitWindow = 0;
        next.hitTargets.clear();
        next.pendingClip = kInvalidActionClip2D;
        next.pendingFacingRight = true;
        next.pendingExpiresBefore = 0;
        ++next.cycle;
        entered = true;
        return true;
    };
    if (input.interrupt) {
        if (requested != kInvalidActionClip2D) {
            if (!start(requested, input.facingRight)) return false;
        } else {
            next.activeClip = kInvalidActionClip2D;
            next.frame = 0;
            next.elapsedInFrame = 0;
            next.hitWindow = 0;
            next.hitTargets.clear();
            next.pendingClip = kInvalidActionClip2D;
            next.pendingFacingRight = true;
            next.pendingExpiresBefore = 0;
            entered = false;
        }
    } else if (requested != kInvalidActionClip2D) {
        if (next.activeClip == kInvalidActionClip2D
            || library_->clips[next.activeClip].frames[next.frame].cancelable) {
            if (!start(requested, input.facingRight)) return false;
        } else if (bufferTicks_ > 0) {
            next.pendingClip = requested;
            next.pendingFacingRight = input.facingRight;
            const auto remaining = UINT64_MAX - tick;
            next.pendingExpiresBefore = remaining <= bufferTicks_
                ? UINT64_MAX : tick + static_cast<std::uint64_t>(bufferTicks_) + 1;
        }
    } else if (next.pendingClip != kInvalidActionClip2D
        && (next.activeClip == kInvalidActionClip2D
            || library_->clips[next.activeClip].frames[next.frame].cancelable)) {
        if (!start(next.pendingClip, next.pendingFacingRight)) return false;
    }
    if (next.activeClip != kInvalidActionClip2D) {
        const auto& clip = library_->clips[next.activeClip];
        const auto& frame = clip.frames[next.frame];
        if (entered && frame.resetHitsOnEnter) {
            ++next.hitWindow;
            next.hitTargets.clear();
        }
        result.active = true;
        result.clip = clip.name;
        result.frame = next.frame;
        result.cycle = next.cycle;
        result.hitWindow = next.hitWindow;
        result.facingRight = next.facingRight;
        result.invulnerable = frame.invulnerable;
        result.motionX = next.facingRight ? frame.motionX : -frame.motionX;
        result.motionY = frame.motionY;
        result.uv = frame.uv;
        if (entered) result.enterEvents = frame.enterEvents;
        for (const auto& box : frame.hitBoxes) {
            const auto transformed = worldBox(box, ownerX, ownerY, next.facingRight);
            if (!finiteBox(transformed)) return false;
            result.worldHitBoxes.push_back(transformed);
        }
        for (const auto& box : frame.hurtBoxes) {
            const auto transformed = worldBox(box, ownerX, ownerY, next.facingRight);
            if (!finiteBox(transformed)) return false;
            result.worldHurtBoxes.push_back(transformed);
        }
        for (const auto& target : targets) {
            if (!target.eligible || std::binary_search(next.hitTargets.begin(),
                                                       next.hitTargets.end(), target.id)) continue;
            for (std::uint32_t hi = 0; hi < result.worldHitBoxes.size(); ++hi) {
                bool hit = false;
                for (const auto& hurt : target.worldHurtBoxes) {
                    if (overlaps(result.worldHitBoxes[hi], hurt)) { hit = true; break; }
                }
                if (hit) {
                    if (next.hitTargets.size() >= 4096) return false;
                    result.hits.push_back({target.id, hi});
                    next.hitTargets.insert(std::lower_bound(next.hitTargets.begin(),
                                                            next.hitTargets.end(), target.id), target.id);
                    break;
                }
            }
        }
        ++next.elapsedInFrame;
    } else {
        result.facingRight = input.facingRight;
    }
    ++next.nextTick;
    state_ = std::move(next);
    out = std::move(result);
    return true;
}

bool ActionRuntime2D::previewMotion(std::uint64_t tick, const ActionInput2D& input,
                                    float& motionX, float& motionY) const {
    ActionStep2D result;
    if (!previewStep(tick, input, 0.0f, 0.0f, result)) return false;
    motionX = result.motionX;
    motionY = result.motionY;
    return true;
}

bool ActionRuntime2D::previewStep(std::uint64_t tick, const ActionInput2D& input,
                                  float ownerX, float ownerY,
                                  ActionStep2D& out) const {
    auto preview = *this;
    return preview.step(tick, input, ownerX, ownerY, {}, out);
}

bool ActionRuntime2D::stepSwept(std::uint64_t tick, const ActionInput2D& input,
                                float previousOwnerX, float previousOwnerY,
                                float ownerX, float ownerY,
                                const std::vector<ActionTarget2D>& targets,
                                ActionStep2D& out,
                                std::span<const ActionBox2D> blockers) {
    return stepSwept(tick, input, previousOwnerX, previousOwnerY,
                     ownerX, ownerY, targets, out, blockers, {});
}

bool ActionRuntime2D::stepSwept(std::uint64_t tick, const ActionInput2D& input,
                                float previousOwnerX, float previousOwnerY,
                                float ownerX, float ownerY,
                                const std::vector<ActionTarget2D>& targets,
                                ActionStep2D& out,
                                std::span<const ActionBox2D> blockers,
                                std::span<const ActionMovingBlocker2D> movingBlockers) {
    return stepPath(tick, input,
        {{0.0f, {previousOwnerX, previousOwnerY}},
         {1.0f, {ownerX, ownerY}}}, targets, out, blockers, movingBlockers);
}

bool ActionRuntime2D::stepPath(std::uint64_t tick, const ActionInput2D& input,
                               const std::vector<ActionPathPoint2D>& ownerPath,
                               const std::vector<ActionTarget2D>& targets,
                               ActionStep2D& out,
                               std::span<const ActionBox2D> blockers) {
    return stepPath(tick, input, ownerPath, targets, out, blockers, {});
}

bool ActionRuntime2D::stepPath(std::uint64_t tick, const ActionInput2D& input,
                               const std::vector<ActionPathPoint2D>& ownerPath,
                               const std::vector<ActionTarget2D>& targets,
                               ActionStep2D& out,
                               std::span<const ActionBox2D> blockers,
                               std::span<const ActionMovingBlocker2D> movingBlockers) {
    if (!validPath(ownerPath) || !validTargets(targets)
        || !validBlockers(blockers)
        || !validMovingBlockers(movingBlockers, blockers.size())) return false;
    auto candidate = *this;
    ActionStep2D result;
    const auto& final = ownerPath.back().position;
    if (!candidate.step(tick, input, final.x, final.y, {}, result)) return false;
    if (result.active) {
        const auto& frame = library_->clips[candidate.state_.activeClip]
            .frames[candidate.state_.frame];
        std::vector<double> blockedAt(frame.hitBoxes.size(),
                                      std::numeric_limits<double>::infinity());
        if (!blockers.empty() || !movingBlockers.empty()) {
            for (std::uint32_t hi = 0; hi < frame.hitBoxes.size(); ++hi) {
                for (std::size_t pi = 1; pi < ownerPath.size(); ++pi) {
                    const auto& start = ownerPath[pi - 1];
                    const auto& end = ownerPath[pi];
                    const auto source = worldBox(frame.hitBoxes[hi],
                        start.position.x, start.position.y, result.facingRight);
                    if (!finiteBox(source)) return false;
                    const double dx = static_cast<double>(end.position.x)
                        - start.position.x;
                    const double dy = static_cast<double>(end.position.y)
                        - start.position.y;
                    for (const auto& blocker : blockers) {
                        if (const auto contact = sweptContact(source, dx, dy, blocker)) {
                            blockedAt[hi] = std::min(blockedAt[hi],
                                static_cast<double>(start.t)
                                    + *contact * (end.t - start.t));
                        }
                    }
                }
                for (const auto& blocker : movingBlockers) {
                    std::vector<float> boundaries;
                    boundaries.reserve(ownerPath.size() + blocker.path.size());
                    for (const auto& point : ownerPath) boundaries.push_back(point.t);
                    for (const auto& point : blocker.path) boundaries.push_back(point.t);
                    std::sort(boundaries.begin(), boundaries.end());
                    boundaries.erase(std::unique(boundaries.begin(), boundaries.end()),
                                     boundaries.end());
                    const auto& final = blocker.path.back().position;
                    for (std::size_t bi = 1; bi < boundaries.size(); ++bi) {
                        const auto startTime = boundaries[bi - 1];
                        const auto endTime = boundaries[bi];
                        const auto ownerStart = positionAt(ownerPath, startTime);
                        const auto ownerEnd = positionAt(ownerPath, endTime);
                        const auto blockerStart = positionAt(blocker.path, startTime);
                        const auto blockerEnd = positionAt(blocker.path, endTime);
                        const auto source = worldBox(frame.hitBoxes[hi],
                            ownerStart.x, ownerStart.y, result.facingRight);
                        ActionBox2D blockerAtStart;
                        if (!finiteBox(source)
                            || !translatedBox(blocker.worldBox,
                                static_cast<double>(blockerStart.x) - final.x,
                                static_cast<double>(blockerStart.y) - final.y,
                                blockerAtStart)) return false;
                        const double relativeX = static_cast<double>(ownerEnd.x)
                            - ownerStart.x - (static_cast<double>(blockerEnd.x)
                                - blockerStart.x);
                        const double relativeY = static_cast<double>(ownerEnd.y)
                            - ownerStart.y - (static_cast<double>(blockerEnd.y)
                                - blockerStart.y);
                        if (const auto contact = sweptContact(source,
                                relativeX, relativeY, blockerAtStart)) {
                            blockedAt[hi] = std::min(blockedAt[hi],
                                static_cast<double>(startTime)
                                    + *contact * (endTime - startTime));
                        }
                    }
                }
            }
        }
        for (const auto& target : targets) {
            if (!target.eligible || std::binary_search(candidate.state_.hitTargets.begin(),
                                                       candidate.state_.hitTargets.end(), target.id)) continue;
            std::vector<float> boundaries;
            boundaries.reserve(ownerPath.size() + target.path.size());
            for (const auto& point : ownerPath) boundaries.push_back(point.t);
            for (const auto& point : target.path) boundaries.push_back(point.t);
            std::sort(boundaries.begin(), boundaries.end());
            boundaries.erase(std::unique(boundaries.begin(), boundaries.end()),
                             boundaries.end());
            struct Segment {
                float startTime, endTime;
                ActionPosition2D ownerStart;
                double relativeX, relativeY;
                double targetStartX, targetStartY;
            };
            std::vector<Segment> segments;
            segments.reserve(boundaries.size() - 1);
            for (std::size_t segment = 1; segment < boundaries.size(); ++segment) {
                const auto startTime = boundaries[segment - 1];
                const auto endTime = boundaries[segment];
                const auto ownerStart = positionAt(ownerPath, startTime);
                const auto ownerEnd = positionAt(ownerPath, endTime);
                if (!std::isfinite(ownerStart.x) || !std::isfinite(ownerStart.y)
                    || !std::isfinite(ownerEnd.x) || !std::isfinite(ownerEnd.y))
                    return false;
                double targetStartX = 0.0, targetStartY = 0.0;
                double targetEndX = 0.0, targetEndY = 0.0;
                if (!target.path.empty()) {
                    const auto atStart = positionAt(target.path, startTime);
                    const auto atEnd = positionAt(target.path, endTime);
                    if (!std::isfinite(atStart.x) || !std::isfinite(atStart.y)
                        || !std::isfinite(atEnd.x) || !std::isfinite(atEnd.y))
                        return false;
                    const auto& current = target.path.back().position;
                    targetStartX = static_cast<double>(atStart.x) - current.x;
                    targetStartY = static_cast<double>(atStart.y) - current.y;
                    targetEndX = static_cast<double>(atEnd.x) - current.x;
                    targetEndY = static_cast<double>(atEnd.y) - current.y;
                } else if (target.movement) {
                    targetStartX = static_cast<double>(target.movement->x)
                        * (startTime - 1.0f);
                    targetStartY = static_cast<double>(target.movement->y)
                        * (startTime - 1.0f);
                    targetEndX = static_cast<double>(target.movement->x)
                        * (endTime - 1.0f);
                    targetEndY = static_cast<double>(target.movement->y)
                        * (endTime - 1.0f);
                }
                segments.push_back({startTime, endTime, ownerStart,
                    static_cast<double>(ownerEnd.x) - ownerStart.x
                        - (targetEndX - targetStartX),
                    static_cast<double>(ownerEnd.y) - ownerStart.y
                        - (targetEndY - targetStartY),
                    targetStartX, targetStartY});
            }
            for (std::uint32_t hi = 0; hi < frame.hitBoxes.size(); ++hi) {
                double earliest = std::numeric_limits<double>::infinity();
                for (const auto& hurt : target.worldHurtBoxes) {
                    for (const auto& segment : segments) {
                        const auto source = worldBox(frame.hitBoxes[hi],
                            segment.ownerStart.x, segment.ownerStart.y,
                            result.facingRight);
                        if (!finiteBox(source)) return false;
                        ActionBox2D targetAtStart;
                        if (!translatedBox(hurt, segment.targetStartX,
                                           segment.targetStartY,
                                           targetAtStart)) return false;
                        if (const auto contact = sweptContact(source,
                                segment.relativeX, segment.relativeY,
                                targetAtStart)) {
                            const double hitTime = segment.startTime
                                + *contact * (segment.endTime - segment.startTime);
                            if (hitTime < blockedAt[hi])
                                earliest = std::min(earliest, hitTime);
                        }
                    }
                }
                if (std::isfinite(earliest)) {
                    if (candidate.state_.hitTargets.size() >= 4096) return false;
                    result.hits.push_back({target.id, hi,
                        static_cast<float>(earliest)});
                    candidate.state_.hitTargets.insert(
                        std::lower_bound(candidate.state_.hitTargets.begin(),
                                         candidate.state_.hitTargets.end(), target.id), target.id);
                    break;
                }
            }
        }
    }
    state_ = std::move(candidate.state_);
    out = std::move(result);
    return true;
}

bool stepActionGroup2D(std::uint64_t tick,
    const std::vector<ActionActor2D>& actors,
    std::vector<ActionStep2D>& out,
    const std::function<bool(std::uint64_t, std::uint64_t)>& canHit,
    std::span<const ActionBox2D> blockers)
{
    return stepActionGroup2D(tick, actors, out, canHit, blockers, {});
}

bool stepActionGroup2D(std::uint64_t tick,
    const std::vector<ActionActor2D>& actors,
    std::vector<ActionStep2D>& out,
    const std::function<bool(std::uint64_t, std::uint64_t)>& canHit,
    std::span<const ActionBox2D> blockers,
    std::span<const ActionMovingBlocker2D> movingBlockers)
{
    if (actors.empty() || actors.size() > 64 || !validBlockers(blockers)
        || !validMovingBlockers(movingBlockers, blockers.size())) return false;
    std::uint64_t previous = 0;
    for (std::size_t i = 0; i < actors.size(); ++i) {
        const auto& actor = actors[i];
        if (!actor.id || actor.id <= previous || !actor.runtime) return false;
        if (actor.previousPosition
            && (!std::isfinite(actor.previousPosition->x)
                || !std::isfinite(actor.previousPosition->y))) return false;
        if (!actor.path.empty()
            && (actor.previousPosition || !validPath(actor.path)
                || actor.path.back().position.x != actor.x
                || actor.path.back().position.y != actor.y)) return false;
        for (std::size_t j = 0; j < i; ++j)
            if (actors[j].runtime == actor.runtime) return false;
        previous = actor.id;
    }

    std::vector<ActionStep2D> preview(actors.size());
    for (std::size_t i = 0; i < actors.size(); ++i) {
        auto candidate = *actors[i].runtime;
        if (!candidate.step(tick, actors[i].input, actors[i].x, actors[i].y,
                            {}, preview[i])) return false;
    }

    std::vector<ActionRuntime2D> proposed;
    std::vector<ActionStep2D> results(actors.size());
    proposed.reserve(actors.size());
    for (const auto& actor : actors) proposed.push_back(*actor.runtime);
    for (std::size_t i = 0; i < actors.size(); ++i) {
        std::vector<ActionTarget2D> targets;
        targets.reserve(actors.size() - 1);
        for (std::size_t j = 0; j < actors.size(); ++j) {
            if (i == j) continue;
            const bool eligible = preview[j].active && !preview[j].invulnerable
                && (!canHit || canHit(actors[i].id, actors[j].id));
            std::optional<ActionPosition2D> movement;
            if (actors[j].path.empty() && actors[j].previousPosition) {
                movement = ActionPosition2D{
                    static_cast<float>(static_cast<double>(actors[j].x)
                        - actors[j].previousPosition->x),
                    static_cast<float>(static_cast<double>(actors[j].y)
                        - actors[j].previousPosition->y)};
            }
            targets.push_back({actors[j].id, preview[j].worldHurtBoxes,
                               eligible, movement, actors[j].path});
        }
        const auto& actor = actors[i];
        const bool movingTarget = std::any_of(targets.begin(), targets.end(),
            [](const ActionTarget2D& target) {
                return target.movement.has_value() || !target.path.empty();
            });
        const std::vector<ActionPathPoint2D> straight{
            {0.0f, actor.previousPosition.value_or(
                ActionPosition2D{actor.x, actor.y})},
            {1.0f, {actor.x, actor.y}}};
        const bool ok = !actor.path.empty()
            ? proposed[i].stepPath(tick, actor.input, actor.path,
                                   targets, results[i], blockers, movingBlockers)
            : actor.previousPosition || movingTarget || !blockers.empty()
                || !movingBlockers.empty()
                ? proposed[i].stepPath(tick, actor.input, straight,
                                       targets, results[i], blockers, movingBlockers)
                : proposed[i].step(tick, actor.input, actor.x, actor.y,
                                   targets, results[i]);
        if (!ok) return false;
    }
    for (std::size_t i = 0; i < actors.size(); ++i)
        *actors[i].runtime = std::move(proposed[i]);
    out = std::move(results);
    return true;
}

} // namespace ayt::ay2d

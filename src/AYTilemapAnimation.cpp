// AYTilemapAnimation.cpp — Phase 3B tick + resolve impl.
//
// design.md §7.2 + §9.4: integer-ms frame remainder and sub-ms tick carry. Each tick
// walks animationTable once. Positive-duration entries sum a cycle and
// walk at most one cycle after skipping complete loops; the historical
// §11 Phase 3 timing budget has not been remeasured for this version.
//
// The hot path (no animations, or no time delta) exits before the
// table walk.

#include "AY2D/Tilemap.h"

#include <limits>

namespace ayt::ay2d {

namespace {

// Lazily size both state vectors before advancing the clock. If the second
// allocation fails, shrink the first back to its prior size so a later tick
// can retry from the same state. Shrinking uint32_t vectors does not allocate.
bool ensureStateSize(TileAnimationState& s, size_t n) noexcept {
    const size_t oldFrameCount = s.currentFrameIdx.size();
    const size_t oldElapsedCount = s.elapsedMs.size();
    try {
        if (oldFrameCount < n) s.currentFrameIdx.resize(n, 0u);
        if (oldElapsedCount < n) s.elapsedMs.resize(n, 0u);
    } catch (...) {
        s.currentFrameIdx.resize(oldFrameCount);
        s.elapsedMs.resize(oldElapsedCount);
        return false;
    }
    return true;
}

} // namespace

void tickTilemapAnimation(Tilemap& t, int64_t nowUs) noexcept {
    // First tick: stash the baseline, do not advance. This avoids a
    // huge initial jump when a stale caller hands in a far-future
    // `nowUs` on the very first call.
    if (!t.hasBeenTicked) {
        if (!ensureStateSize(t.animationState, t.animationTable.size()))
            return;
        t.lastTickUs    = nowUs;
        t.subMillisecondUs = 0;
        t.hasBeenTicked = true;
        return;
    }

    if (nowUs < t.lastTickUs) {
        t.lastTickUs = nowUs;
        t.subMillisecondUs = 0;
        return;
    }
    // Subtract as unsigned only after the order check: a forward jump across
    // INT64_MIN..INT64_MAX is valid but signed subtraction would overflow.
    const uint64_t deltaUs = static_cast<uint64_t>(nowUs)
        - static_cast<uint64_t>(t.lastTickUs);
    if (deltaUs == 0) return;

    const size_t n = t.animationTable.size();
    if (n == 0) {
        t.lastTickUs = nowUs;
        t.subMillisecondUs = 0;
        return; // no animations registered: no pre-registration backlog
    }

    // Carry microseconds across calls without overflowing even when the
    // signed clock crosses INT64_MIN..INT64_MAX.
    uint64_t deltaMs = deltaUs / 1000u;
    uint32_t fractionalUs = static_cast<uint32_t>(deltaUs % 1000u)
        + t.subMillisecondUs;
    if (fractionalUs >= 1000u) {
        ++deltaMs;
        fractionalUs -= 1000u;
    }
    if (deltaMs == 0) {
        t.lastTickUs = nowUs;
        t.subMillisecondUs = static_cast<uint16_t>(fractionalUs);
        return;
    }

    if (!ensureStateSize(t.animationState, n)) return;
    t.lastTickUs = nowUs;
    t.subMillisecondUs = static_cast<uint16_t>(fractionalUs);

    for (size_t i = 0; i < n; ++i) {
        const auto& frames = t.animationTable[i];
        if (frames.empty()) continue;        // no anim -> tile id stays static

        uint32_t& elapsed  = t.animationState.elapsedMs[i];
        uint32_t& frameIdx = t.animationState.currentFrameIdx[i];
        uint64_t remaining = static_cast<uint64_t>(elapsed) + deltaMs;

        // All-positive clips have a finite cycle. Skip complete loops before
        // walking at most one cycle, so a very long pause cannot produce a
        // proportional number of frame transitions.
        uint64_t cycleMs = 0u;
        bool allPositive = true;
        for (const TileFrame& frame : frames) {
            if (frame.durationMs == 0u
                || cycleMs > (std::numeric_limits<uint64_t>::max)()
                                  - frame.durationMs) {
                allPositive = false;
                break;
            }
            cycleMs += frame.durationMs;
        }
        if (allPositive && remaining >= cycleMs) {
            remaining %= cycleMs;
            frameIdx = static_cast<uint32_t>(frameIdx % frames.size());
        }

        // A zero-duration frame stops playback at that frame. Otherwise the
        // reduced remainder can cross at most one cycle.
        for (size_t traversed = 0u; traversed < frames.size(); ++traversed) {
            const TileFrame& f = frames[frameIdx % frames.size()];
            if (f.durationMs == 0u || remaining < f.durationMs) break;
            remaining -= f.durationMs;
            frameIdx = (frameIdx + 1u) % static_cast<uint32_t>(frames.size());
        }
        // A zero-duration frame can retain arbitrarily large elapsed time;
        // keep the public uint32 state monotone rather than wrapping it.
        elapsed = static_cast<uint32_t>(remaining >
            (std::numeric_limits<uint32_t>::max)()
                ? (std::numeric_limits<uint32_t>::max)() : remaining);
    }
}

uint32_t resolveAnimatedTileId(const Tilemap& t, uint32_t sourceTileId) noexcept {
    if (sourceTileId >= t.animationTable.size()) return sourceTileId;
    const auto& frames = t.animationTable[sourceTileId];
    if (frames.empty()) return sourceTileId;
    // Rendering may resolve immediately after registration and before
    // the first tick has lazily sized the state vectors. Missing state
    // means the animation is still on frame zero (AH-5 / §13.37).
    const uint32_t frameIndex = sourceTileId < t.animationState.currentFrameIdx.size()
        ? t.animationState.currentFrameIdx[sourceTileId]
        : 0u;
    const size_t idx = frameIndex % frames.size();
    return frames[idx].frameTileId;
}

} // namespace ayt::ay2d

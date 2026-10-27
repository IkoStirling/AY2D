#include <AY2D/SpriteClipSequence2D.h>

#include <algorithm>
#include <utility>

namespace ayt::ay2d {

bool SpriteClipSequence2D::setBase(const SpriteClipSet2D& set,
                                   std::string_view clipName,
                                   bool mirrorX, bool phaseMatch) {
    if (set_ && set_ != &set) return false;
    const auto* clip = set.find(clipName);
    if (!clip || !clip->loop) return false;
    std::string nextName(clipName);
    if (!oneShotActive_ && (!player_.clip() || player_.clip() != clip)) {
        if (!player_.clip() || !phaseMatch) {
            if (!player_.select(set, clipName)) return false;
        } else if (!player_.selectLoopPhaseMatched(set, clipName)) {
            return false;
        }
    }
    set_ = &set;
    baseClipName_.swap(nextName);
    baseMirrorX_ = mirrorX;
    if (!oneShotActive_) activeMirrorX_ = mirrorX;
    return true;
}

bool SpriteClipSequence2D::playOnce(std::string_view clipName,
                                    bool mirrorX, bool interrupt) {
    if (!set_ || baseClipName_.empty() ||
        (oneShotActive_ && !interrupt)) return false;
    const auto* clip = set_->find(clipName);
    if (!clip || clip->loop || !player_.select(*set_, clipName)) return false;
    oneShotActive_ = true;
    activeMirrorX_ = mirrorX;
    queuedClipName_.clear();
    queuedMirrorX_ = false;
    return true;
}

bool SpriteClipSequence2D::queueOnce(std::string_view clipName,
                                     bool mirrorX) {
    if (!set_ || !oneShotActive_ || !queuedClipName_.empty()) return false;
    const auto* clip = set_->find(clipName);
    if (!clip || clip->loop) return false;
    queuedClipName_ = clipName;
    queuedMirrorX_ = mirrorX;
    return true;
}

SpriteClipSequenceAdvance2D SpriteClipSequence2D::advanceUs(
    std::uint64_t deltaUs, const SpriteClipPlayer2D::CueVisitor& onCue) {
    SpriteClipSequenceAdvance2D result;
    if (!oneShotActive_) {
        result.playback = player_.advanceUs(deltaUs, onCue);
        return result;
    }
    const auto accumulate = [&](const SpriteClipAdvance2D& part) {
        result.playback.cueCount += part.cueCount;
        result.playback.cueOverflow |= part.cueOverflow;
        result.playback.sample = part.sample;
    };
    std::uint64_t remainingDelta = deltaUs;
    while (oneShotActive_) {
        std::uint64_t totalUs = 0;
        for (const auto& frame : player_.clip()->frames)
            totalUs += std::uint64_t(frame.durationMs) * 1000u;
        const auto remaining = totalUs - std::min(player_.elapsedUs(), totalUs);
        const auto step = std::min(remainingDelta, remaining);
        accumulate(player_.advanceUs(step, onCue));
        remainingDelta -= step;
        if (!result.playback.sample.finished || !player_.playing())
            return result;
        if (!queuedClipName_.empty()) {
            if (!player_.select(*set_, queuedClipName_)) return result;
            activeMirrorX_ = queuedMirrorX_;
            queuedClipName_.clear();
            queuedMirrorX_ = false;
            result.startedQueuedOneShot = true;
            continue;
        }
        if (!player_.select(*set_, baseClipName_)) return result;
        oneShotActive_ = false;
        activeMirrorX_ = baseMirrorX_;
        result.returnedToBase = true;
    }
    accumulate(player_.advanceUs(remainingDelta, onCue));
    return result;
}

SpriteClipSequenceAdvance2D SpriteClipSequence2D::advanceTaggedUs(
    std::uint64_t deltaUs, const TaggedCueVisitor& onCue) {
    if (!onCue) return advanceUs(deltaUs);
    return advanceUs(deltaUs,
        [this, &onCue](std::string_view cue, std::uint32_t frame,
                       std::uint64_t cycle) {
            const auto* active = player_.clip();
            if (!active) return;
            onCue(SpriteClipSequenceCue2D{
                active->name, cue, frame, cycle, activeMirrorX_});
        });
}

bool SpriteClipSequence2D::snapshot(SpriteClipSequenceSnapshot2D& out) const {
    if (!set_ || baseClipName_.empty()) return false;
    SpriteClipPlayer2D base;
    SpriteClipPlaybackSnapshot2D baseState;
    if (!base.select(*set_, baseClipName_) || !base.snapshot(baseState))
        return false;
    SpriteClipSequenceSnapshot2D candidate;
    candidate.baseClipName = baseClipName_;
    candidate.baseTimelineFingerprint = baseState.timelineFingerprint;
    if (!player_.snapshot(candidate.playback)) return false;
    candidate.baseMirrorX = baseMirrorX_;
    candidate.activeMirrorX = activeMirrorX_;
    candidate.oneShotActive = oneShotActive_;
    if (!queuedClipName_.empty()) {
        SpriteClipPlayer2D queued;
        SpriteClipPlaybackSnapshot2D queuedState;
        if (!queued.select(*set_, queuedClipName_) ||
            !queued.snapshot(queuedState)) return false;
        candidate.queuedClipName = queuedClipName_;
        candidate.queuedTimelineFingerprint = queuedState.timelineFingerprint;
        candidate.queuedMirrorX = queuedMirrorX_;
    }
    out = std::move(candidate);
    return true;
}

bool SpriteClipSequence2D::restore(
    const SpriteClipSet2D& set, const SpriteClipSequenceSnapshot2D& state) {
    if ((state.version != 1 && state.version != 2) ||
        state.baseClipName.empty() ||
        (state.version == 1 && !state.queuedClipName.empty()) ||
        (!state.oneShotActive && !state.queuedClipName.empty()) ||
        (state.queuedClipName.empty() &&
         (state.queuedTimelineFingerprint != 0 || state.queuedMirrorX)))
        return false;
    SpriteClipPlayer2D base;
    SpriteClipPlaybackSnapshot2D baseState;
    if (!base.select(set, state.baseClipName) || !base.clip()->loop ||
        !base.snapshot(baseState) ||
        baseState.timelineFingerprint != state.baseTimelineFingerprint)
        return false;
    SpriteClipPlayer2D active;
    if (!active.restore(set, state.playback) ||
        active.clip()->loop == state.oneShotActive ||
        (!state.oneShotActive &&
         (active.clip()->name != state.baseClipName ||
          state.activeMirrorX != state.baseMirrorX))) return false;
    if (!state.queuedClipName.empty()) {
        SpriteClipPlayer2D queued;
        SpriteClipPlaybackSnapshot2D queuedState;
        if (!queued.select(set, state.queuedClipName) ||
            queued.clip()->loop || !queued.snapshot(queuedState) ||
            queuedState.timelineFingerprint !=
                state.queuedTimelineFingerprint) return false;
    }
    std::string nextBase = state.baseClipName;
    std::string nextQueued = state.queuedClipName;
    player_ = std::move(active);
    baseClipName_.swap(nextBase);
    set_ = &set;
    baseMirrorX_ = state.baseMirrorX;
    activeMirrorX_ = state.activeMirrorX;
    oneShotActive_ = state.oneShotActive;
    queuedClipName_.swap(nextQueued);
    queuedMirrorX_ = state.queuedMirrorX;
    return true;
}

void SpriteClipSequence2D::clear() noexcept {
    player_.clear();
    set_ = nullptr;
    baseClipName_.clear();
    baseMirrorX_ = false;
    activeMirrorX_ = false;
    oneShotActive_ = false;
    queuedClipName_.clear();
    queuedMirrorX_ = false;
}

} // namespace ayt::ay2d

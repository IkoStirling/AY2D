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
    return true;
}

SpriteClipSequenceAdvance2D SpriteClipSequence2D::advanceUs(
    std::uint64_t deltaUs, const SpriteClipPlayer2D::CueVisitor& onCue) {
    SpriteClipSequenceAdvance2D result;
    if (!oneShotActive_) {
        result.playback = player_.advanceUs(deltaUs, onCue);
        return result;
    }
    std::uint64_t totalUs = 0;
    for (const auto& frame : player_.clip()->frames)
        totalUs += std::uint64_t(frame.durationMs) * 1000u;
    const auto remaining = totalUs - std::min(player_.elapsedUs(), totalUs);
    const auto oneShotStep = std::min(deltaUs, remaining);
    result.playback = player_.advanceUs(oneShotStep, onCue);
    if (!result.playback.sample.finished || !player_.playing()) return result;
    if (!player_.select(*set_, baseClipName_)) return result;
    oneShotActive_ = false;
    activeMirrorX_ = baseMirrorX_;
    const auto base = player_.advanceUs(deltaUs - oneShotStep, onCue);
    result.playback.cueCount += base.cueCount;
    result.playback.cueOverflow |= base.cueOverflow;
    result.playback.sample = base.sample;
    result.returnedToBase = true;
    return result;
}

void SpriteClipSequence2D::clear() noexcept {
    player_.clear();
    set_ = nullptr;
    baseClipName_.clear();
    baseMirrorX_ = false;
    activeMirrorX_ = false;
    oneShotActive_ = false;
}

} // namespace ayt::ay2d

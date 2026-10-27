#pragma once

#include <AY2D/SpriteClip2D.h>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace ayt::ay2d {

struct SpriteClipSequenceAdvance2D {
    SpriteClipAdvance2D playback{};
    bool startedQueuedOneShot = false;
    bool returnedToBase = false;
};

/// Transient cue context during a sequence advance. Views borrow the bound
/// immutable clip set and are valid only while the visitor is running.
struct SpriteClipSequenceCue2D {
    std::string_view clipName;
    std::string_view cueName;
    std::uint32_t frameIndex = 0;
    std::uint64_t cycle = 0;
    bool mirrorX = false;
};

/// Saveable presentation state for the base/one-shot controller. Both the
/// active clip and return loop are bound to timing/cue fingerprints.
struct SpriteClipSequenceSnapshot2D {
    std::uint32_t version = 2;
    std::string baseClipName;
    std::uint64_t baseTimelineFingerprint = 0;
    SpriteClipPlaybackSnapshot2D playback;
    bool baseMirrorX = false;
    bool activeMirrorX = false;
    bool oneShotActive = false;
    std::string queuedClipName;
    std::uint64_t queuedTimelineFingerprint = 0;
    bool queuedMirrorX = false;
};

/// Presentation-only loop plus temporary one-shot player with one explicit
/// queued follow-up. Gameplay selects clips, owns priority/interruption policy
/// and keeps the immutable set alive.
/// This does not drive simulation, hit boxes or authoritative events.
class SpriteClipSequence2D {
public:
    using TaggedCueVisitor =
        std::function<void(const SpriteClipSequenceCue2D&)>;
    /// Set the desired looping clip. While a one-shot is active, this changes
    /// only the return destination. When showing a loop, phaseMatch requests
    /// normalized phase transfer; otherwise a changed clip restarts.
    /// Failure leaves the current playback and destination unchanged.
    [[nodiscard]] bool setBase(const SpriteClipSet2D& set,
                               std::string_view clipName,
                               bool mirrorX = false,
                               bool phaseMatch = false);

    /// Play a non-loop clip over the base. `interrupt` explicitly replaces an
    /// active one-shot; otherwise a busy request fails without changing state.
    [[nodiscard]] bool playOnce(std::string_view clipName,
                                bool mirrorX = false,
                                bool interrupt = false);

    /// Queue one non-loop clip after the active one-shot and before the base.
    /// A busy queue or absent active one-shot rejects without changing state.
    /// A successful interrupting playOnce clears the queued follow-up.
    [[nodiscard]] bool queueOnce(std::string_view clipName,
                                 bool mirrorX = false);

    /// Advance the one-shot for up to its remaining duration, then enter the
    /// latest base and spend any remaining time there. Cues from both clips
    /// are visited in order; the base entry cue fires at the transition.
    [[nodiscard]] SpriteClipSequenceAdvance2D advanceUs(
        std::uint64_t deltaUs,
        const SpriteClipPlayer2D::CueVisitor& onCue = {});

    /// Like advanceUs, but tags each visited cue with the active clip and
    /// mirror state, including across a queued one-shot and base transition.
    /// The visitor is presentation-only and must not mutate this sequence.
    [[nodiscard]] SpriteClipSequenceAdvance2D advanceTaggedUs(
        std::uint64_t deltaUs, const TaggedCueVisitor& onCue);

    /// Capture or restore both the active clock and its return destination.
    /// Failure preserves the output snapshot or live sequence respectively.
    [[nodiscard]] bool snapshot(SpriteClipSequenceSnapshot2D& out) const;
    [[nodiscard]] bool restore(const SpriteClipSet2D& set,
                               const SpriteClipSequenceSnapshot2D& state);

    void clear() noexcept;
    [[nodiscard]] const SpriteClipPlayer2D& player() const noexcept
    { return player_; }
    /// Pause or resume the active clip without changing the sequence route.
    void setPlaying(bool value) noexcept { player_.setPlaying(value); }
    [[nodiscard]] bool playing() const noexcept { return player_.playing(); }
    [[nodiscard]] bool mirrorX() const noexcept { return activeMirrorX_; }
    [[nodiscard]] bool oneShotActive() const noexcept { return oneShotActive_; }
    [[nodiscard]] std::string_view queuedClipName() const noexcept
    { return queuedClipName_; }
    [[nodiscard]] std::string_view baseClipName() const noexcept
    { return baseClipName_; }

private:
    const SpriteClipSet2D* set_ = nullptr;
    SpriteClipPlayer2D player_;
    std::string baseClipName_;
    bool baseMirrorX_ = false;
    bool activeMirrorX_ = false;
    bool oneShotActive_ = false;
    std::string queuedClipName_;
    bool queuedMirrorX_ = false;
};

} // namespace ayt::ay2d

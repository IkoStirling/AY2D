#pragma once

#include <AY2D/FrameTimeline2D.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace ayt::ay2d {

struct SpriteClipPage2D {
    std::string texturePath;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

struct SpriteClipSocket2D {
    std::string name;
    // Top-left coordinates on the logical, untrimmed canvas.
    std::int32_t x = 0;
    std::int32_t y = 0;
};

struct SpriteClipFrame2D {
    std::uint32_t page = 0;
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t canvasWidth = 0;
    std::uint32_t canvasHeight = 0;
    std::uint32_t trimX = 0;
    std::uint32_t trimY = 0;
    std::int32_t pivotX = 0;
    std::int32_t pivotY = 0;
    std::uint32_t durationMs = 100;
    std::vector<std::string> cues;
    std::vector<SpriteClipSocket2D> sockets;
};

struct SpriteClip2D {
    std::string name;
    bool loop = true;
    std::vector<SpriteClipFrame2D> frames;
};

/// Immutable after validation while a SpriteClipPlayer2D borrows it.
struct SpriteClipSet2D {
    std::vector<SpriteClipPage2D> pages;
    std::vector<SpriteClip2D> clips;

    /// Validate bounded geometry, paths, names and timing. The set is not
    /// modified on failure. Error text is intended for authoring diagnostics.
    [[nodiscard]] bool validate(std::string* error = nullptr) const;
    [[nodiscard]] const SpriteClip2D* find(std::string_view name) const noexcept;
};

/// Verify two complete clip sets can switch artwork without changing their
/// action timeline or named attachment contract. Clip order, atlas layout,
/// frame rectangles, canvas size, pivots and socket positions may differ.
/// Names, loop modes, per-frame timing/cues and per-frame socket names must
/// match. This is an authoring/loading check; it does not exchange GPU pages.
[[nodiscard]] bool spriteClipArtSwapCompatible2D(
    const SpriteClipSet2D& source, const SpriteClipSet2D& target,
    std::string* error = nullptr);

struct SpriteClipPose2D {
    std::string_view texturePath;
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    // Local quad center relative to the actor anchor, in world units, Y-up.
    float centerX = 0, centerY = 0;
    float width = 0, height = 0;
};

/// Derive UVs and stable anchor-relative placement from a single frame.
/// unitsPerPixel is independent of the project's viewport resolution.
[[nodiscard]] bool spriteClipPose2D(const SpriteClipSet2D& set,
                                    const SpriteClipFrame2D& frame,
                                    float unitsPerPixel,
                                    SpriteClipPose2D& out) noexcept;

/// Reflect the trimmed quad around the logical pivot. Pair this with a
/// horizontal UV flip; flipping only the UVs reflects around the trim center.
[[nodiscard]] bool spriteClipPose2D(const SpriteClipSet2D& set,
                                    const SpriteClipFrame2D& frame,
                                    float unitsPerPixel, bool mirrorX,
                                    SpriteClipPose2D& out) noexcept;

/// Resolve a named socket relative to the same frame pivot, in world units.
[[nodiscard]] bool spriteClipSocket2D(const SpriteClipFrame2D& frame,
                                      std::string_view name,
                                      float unitsPerPixel,
                                      float& x, float& y) noexcept;

/// Socket coordinates use the same logical-pivot reflection as the quad.
[[nodiscard]] bool spriteClipSocket2D(const SpriteClipFrame2D& frame,
                                      std::string_view name,
                                      float unitsPerPixel, bool mirrorX,
                                      float& x, float& y) noexcept;

struct SpriteClipAdvance2D {
    FrameSample2D sample{};
    std::uint32_t cueCount = 0;
    bool cueOverflow = false;
};

/// Portable presentation-clock state for a named clip. The fingerprint binds
/// it to the clip's loop, frame timing and cues, but permits art-only changes.
/// Gameplay persists this alongside its own action and actor state.
struct SpriteClipPlaybackSnapshot2D {
    std::uint32_t version = 1;
    std::string clipName;
    std::uint64_t timelineFingerprint = 0;
    std::uint64_t elapsedUs = 0;
    bool playing = true;
    bool pendingInitialEntry = false;
};

/// Presentation-only variable-duration player. The borrowed set must outlive
/// the player, and must not be modified while bound. Gameplay time and saving
/// remain caller-owned. Each Sprite must have only one presentation writer.
class SpriteClipPlayer2D {
public:
    using CueVisitor = std::function<void(std::string_view, std::uint32_t,
                                          std::uint64_t)>;

    /// On failure retain the previous selection and clock.
    [[nodiscard]] bool select(const SpriteClipSet2D& set,
                              std::string_view clipName);
    /// Switch between looping direction variants at the same normalized
    /// phase, retaining play/pause state. No entry cue is emitted merely by
    /// switching. The new clip's cycle counter starts at zero. Both clips
    /// must loop; failure retains the previous selection and clock.
    [[nodiscard]] bool selectLoopPhaseMatched(const SpriteClipSet2D& set,
                                              std::string_view clipName);
    void clear() noexcept;
    void setPlaying(bool playing) noexcept { _playing = playing; }
    [[nodiscard]] bool playing() const noexcept { return _playing; }
    [[nodiscard]] std::uint64_t elapsedUs() const noexcept { return _elapsedUs; }
    [[nodiscard]] const SpriteClip2D* clip() const noexcept { return _clip; }
    [[nodiscard]] const SpriteClipFrame2D* frame() const noexcept;
    [[nodiscard]] FrameSample2D sample() const noexcept;
    /// Capture the selected clip and clock. Failure leaves out unchanged.
    [[nodiscard]] bool snapshot(SpriteClipPlaybackSnapshot2D& out) const;
    /// Restore against matching clip timing/cues without dispatching cues.
    /// Failure leaves this player's current selection and clock untouched.
    [[nodiscard]] bool restore(const SpriteClipSet2D& set,
                               const SpriteClipPlaybackSnapshot2D& state);
    /// Emit initial and crossed-frame cues. At most 4096 frame entries are
    /// visited per call; cueOverflow explicitly reports any omitted entries.
    [[nodiscard]] SpriteClipAdvance2D advanceUs(
        std::uint64_t deltaUs, const CueVisitor& onCue = {});

private:
    const SpriteClipSet2D* _set = nullptr;
    const SpriteClip2D* _clip = nullptr;
    FrameTimeline2D _timeline;
    std::vector<std::uint64_t> _endsUs;
    std::uint64_t _elapsedUs = 0;
    bool _playing = true;
    bool _pendingInitialEntry = false;
};

} // namespace ayt::ay2d

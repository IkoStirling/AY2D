#pragma once

#include <cstdint>
#include <span>

namespace ayt::ay2d::editor
{

enum class SpriteAnimationPlaybackMode : std::uint8_t {
    Loop = 0,
    Once = 1,
};

struct SpriteAnimationDraft {
    std::uint32_t columns = 1;
    std::uint32_t rows = 1;
    std::uint32_t firstFrame = 0;
    std::uint32_t frameCount = 1;
    std::uint32_t frameDurationMs = 100;
    SpriteAnimationPlaybackMode playbackMode =
        SpriteAnimationPlaybackMode::Loop;
    bool playing = true;
};

struct SpriteAnimationCellRect {
    float minU = 0.0f;
    float minV = 0.0f;
    float maxU = 1.0f;
    float maxV = 1.0f;
};

struct SpriteAnimationTrimResult {
    bool available = false;
    bool allEmpty = false;
    std::uint32_t trimmedFrames = 0;
};

// UI-independent authoring state for a regular-grid sprite animation.
//
// Cell zero is the top-left cell. Selection and playback both advance
// left-to-right and then top-to-bottom, matching SpriteAnimationComponent.
class SpriteAnimationAuthoringModel final {
public:
    [[nodiscard]] const SpriteAnimationDraft& draft() const noexcept {
        return _draft;
    }

    void setSheetSize(std::uint32_t widthPx, std::uint32_t heightPx) noexcept;
    [[nodiscard]] std::uint32_t sheetWidthPx() const noexcept {
        return _sheetWidthPx;
    }
    [[nodiscard]] std::uint32_t sheetHeightPx() const noexcept {
        return _sheetHeightPx;
    }
    [[nodiscard]] bool hasSheet() const noexcept;

    void setDraft(SpriteAnimationDraft draft) noexcept;
    void setGrid(std::uint32_t columns, std::uint32_t rows) noexcept;
    void selectRange(std::uint32_t anchorCell,
                     std::uint32_t focusCell) noexcept;
    /// Select a whole row relative to firstFrame's row, wrapping at either end.
    /// Zero selects the current row. Duration and playback settings are kept.
    void selectAdjacentRow(std::int32_t delta) noexcept;
    /// Inspect original top-left RGBA8/BGRA8 pixels (alpha is byte 3).
    /// Only alpha==0 cells at the END of the requested range are excluded;
    /// leading/intermediate blanks remain. Texel centers follow the UV grid,
    /// including fractional cells; there must be at least one pixel per cell.
    /// Missing/short pixels, subpixel cells or an all-empty range leave the
    /// requested range unchanged. No image data is retained by the model.
    [[nodiscard]] SpriteAnimationTrimResult trimTrailingEmptyFrames(
        std::span<const std::uint8_t> pixels) noexcept;
    /// Restore playback of the complete draft range without losing its bounds.
    void clearTrailingEmptyTrim() noexcept;
    /// Actual preview/apply count; draft().frameCount is the requested count.
    [[nodiscard]] std::uint32_t previewFrameCount() const noexcept {
        return _previewFrameCount;
    }
    void setFrameDurationMs(std::uint32_t durationMs) noexcept;
    void setPlaybackMode(SpriteAnimationPlaybackMode mode) noexcept;

    [[nodiscard]] std::uint32_t cellCount() const noexcept;
    [[nodiscard]] std::uint32_t selectedLastFrame() const noexcept;
    [[nodiscard]] std::uint32_t currentFrameOffset() const noexcept {
        return _currentFrameOffset;
    }
    [[nodiscard]] std::uint32_t currentCell() const noexcept;
    [[nodiscard]] SpriteAnimationCellRect cellRect(
        std::uint32_t cell) const noexcept;
    [[nodiscard]] std::uint32_t cellAtPixel(float x, float y) const noexcept;

    void play() noexcept;
    void pause() noexcept;
    void stop() noexcept;
    void stepForward() noexcept;
    void stepBackward() noexcept;
    void scrubToOffset(std::uint32_t offset) noexcept;
    void tick(std::uint64_t elapsedMicroseconds) noexcept;

    [[nodiscard]] bool isPlaying() const noexcept { return _playing; }
    [[nodiscard]] bool isFinished() const noexcept { return _finished; }

private:
    void normalizeDraft() noexcept;
    void resetPlayhead() noexcept;

    SpriteAnimationDraft _draft{};
    std::uint32_t _sheetWidthPx = 0;
    std::uint32_t _sheetHeightPx = 0;
    std::uint32_t _currentFrameOffset = 0;
    std::uint32_t _previewFrameCount = 1;
    std::uint64_t _elapsedMicroseconds = 0;
    bool _playing = true;
    bool _finished = false;
};

} // namespace ayt::ay2d::editor

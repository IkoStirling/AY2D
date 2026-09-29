#pragma once

#include <cstdint>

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
    std::uint64_t _elapsedMicroseconds = 0;
    bool _playing = true;
    bool _finished = false;
};

} // namespace ayt::ay2d::editor

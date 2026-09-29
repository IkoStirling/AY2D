#include <AY2DEditor/SpriteAnimationAuthoringModel.h>

#include <algorithm>
#include <limits>

namespace ayt::ay2d::editor
{
namespace
{
constexpr std::uint32_t kMaxGridAxis = 4096u;
constexpr std::uint32_t kMaxDurationMs = 60u * 60u * 1000u;

std::uint32_t clampedCellCount(std::uint32_t columns,
                               std::uint32_t rows) noexcept
{
    const std::uint64_t count = static_cast<std::uint64_t>(columns)
        * static_cast<std::uint64_t>(rows);
    return static_cast<std::uint32_t>(std::min<std::uint64_t>(
        count, (std::numeric_limits<std::uint32_t>::max)()));
}
} // namespace

void SpriteAnimationAuthoringModel::setSheetSize(
    std::uint32_t widthPx, std::uint32_t heightPx) noexcept
{
    _sheetWidthPx = widthPx;
    _sheetHeightPx = heightPx;
}

bool SpriteAnimationAuthoringModel::hasSheet() const noexcept
{
    return _sheetWidthPx > 0u && _sheetHeightPx > 0u;
}

void SpriteAnimationAuthoringModel::setDraft(
    SpriteAnimationDraft draft) noexcept
{
    _draft = draft;
    normalizeDraft();
    resetPlayhead();
    _playing = _draft.playing;
}

void SpriteAnimationAuthoringModel::setGrid(
    std::uint32_t columns, std::uint32_t rows) noexcept
{
    _draft.columns = columns;
    _draft.rows = rows;
    normalizeDraft();
    resetPlayhead();
}

void SpriteAnimationAuthoringModel::selectRange(
    std::uint32_t anchorCell, std::uint32_t focusCell) noexcept
{
    const std::uint32_t cells = cellCount();
    if (cells == 0u) return;
    anchorCell = std::min(anchorCell, cells - 1u);
    focusCell = std::min(focusCell, cells - 1u);
    _draft.firstFrame = std::min(anchorCell, focusCell);
    _draft.frameCount = std::max(anchorCell, focusCell)
        - _draft.firstFrame + 1u;
    resetPlayhead();
}

void SpriteAnimationAuthoringModel::setFrameDurationMs(
    std::uint32_t durationMs) noexcept
{
    _draft.frameDurationMs = std::clamp(durationMs, 1u, kMaxDurationMs);
    _elapsedMicroseconds = 0u;
}

void SpriteAnimationAuthoringModel::setPlaybackMode(
    SpriteAnimationPlaybackMode mode) noexcept
{
    _draft.playbackMode = mode;
    resetPlayhead();
}

std::uint32_t SpriteAnimationAuthoringModel::cellCount() const noexcept
{
    return clampedCellCount(_draft.columns, _draft.rows);
}

std::uint32_t SpriteAnimationAuthoringModel::selectedLastFrame() const noexcept
{
    const std::uint32_t cells = cellCount();
    if (cells == 0u) return 0u;
    const std::uint64_t last = static_cast<std::uint64_t>(_draft.firstFrame)
        + static_cast<std::uint64_t>(_draft.frameCount) - 1u;
    return static_cast<std::uint32_t>(std::min<std::uint64_t>(
        last, static_cast<std::uint64_t>(cells - 1u)));
}

std::uint32_t SpriteAnimationAuthoringModel::currentCell() const noexcept
{
    return _draft.firstFrame + _currentFrameOffset;
}

SpriteAnimationCellRect SpriteAnimationAuthoringModel::cellRect(
    std::uint32_t cell) const noexcept
{
    SpriteAnimationCellRect result{};
    const std::uint32_t cells = cellCount();
    if (cells == 0u) return result;
    cell = std::min(cell, cells - 1u);
    const std::uint32_t column = cell % _draft.columns;
    const std::uint32_t row = cell / _draft.columns;
    const float width = 1.0f / static_cast<float>(_draft.columns);
    const float height = 1.0f / static_cast<float>(_draft.rows);
    result.minU = static_cast<float>(column) * width;
    result.minV = static_cast<float>(row) * height;
    result.maxU = static_cast<float>(column + 1u) * width;
    result.maxV = static_cast<float>(row + 1u) * height;
    return result;
}

std::uint32_t SpriteAnimationAuthoringModel::cellAtPixel(
    float x, float y) const noexcept
{
    if (!hasSheet() || cellCount() == 0u) return 0u;
    const float clampedX = std::clamp(x, 0.0f,
        static_cast<float>(_sheetWidthPx) - 0.001f);
    const float clampedY = std::clamp(y, 0.0f,
        static_cast<float>(_sheetHeightPx) - 0.001f);
    const auto column = std::min<std::uint32_t>(
        static_cast<std::uint32_t>(clampedX
            * static_cast<float>(_draft.columns)
            / static_cast<float>(_sheetWidthPx)),
        _draft.columns - 1u);
    const auto row = std::min<std::uint32_t>(
        static_cast<std::uint32_t>(clampedY
            * static_cast<float>(_draft.rows)
            / static_cast<float>(_sheetHeightPx)),
        _draft.rows - 1u);
    return row * _draft.columns + column;
}

void SpriteAnimationAuthoringModel::play() noexcept
{
    if (_finished) resetPlayhead();
    _playing = true;
}

void SpriteAnimationAuthoringModel::pause() noexcept
{
    _playing = false;
}

void SpriteAnimationAuthoringModel::stop() noexcept
{
    resetPlayhead();
    _playing = false;
}

void SpriteAnimationAuthoringModel::stepForward() noexcept
{
    const std::uint32_t count = _draft.frameCount;
    if (count <= 1u) return;
    _playing = false;
    _finished = false;
    _elapsedMicroseconds = 0u;
    _currentFrameOffset = (_currentFrameOffset + 1u) % count;
}

void SpriteAnimationAuthoringModel::stepBackward() noexcept
{
    const std::uint32_t count = _draft.frameCount;
    if (count <= 1u) return;
    _playing = false;
    _finished = false;
    _elapsedMicroseconds = 0u;
    _currentFrameOffset = _currentFrameOffset == 0u
        ? count - 1u : _currentFrameOffset - 1u;
}

void SpriteAnimationAuthoringModel::scrubToOffset(
    std::uint32_t offset) noexcept
{
    _currentFrameOffset = std::min(offset, _draft.frameCount - 1u);
    _elapsedMicroseconds = 0u;
    _finished = false;
}

void SpriteAnimationAuthoringModel::tick(
    std::uint64_t elapsedMicroseconds) noexcept
{
    if (!_playing || _finished || _draft.frameCount <= 1u) return;
    _elapsedMicroseconds += elapsedMicroseconds;
    const std::uint64_t duration =
        static_cast<std::uint64_t>(_draft.frameDurationMs) * 1000u;
    const std::uint64_t frames = _elapsedMicroseconds / duration;
    if (frames == 0u) return;
    _elapsedMicroseconds %= duration;

    if (_draft.playbackMode == SpriteAnimationPlaybackMode::Loop) {
        _currentFrameOffset = static_cast<std::uint32_t>(
            (static_cast<std::uint64_t>(_currentFrameOffset) + frames)
            % _draft.frameCount);
        return;
    }

    const std::uint64_t next =
        static_cast<std::uint64_t>(_currentFrameOffset) + frames;
    if (next >= _draft.frameCount - 1u) {
        _currentFrameOffset = _draft.frameCount - 1u;
        _finished = true;
        _playing = false;
        _elapsedMicroseconds = 0u;
    } else {
        _currentFrameOffset = static_cast<std::uint32_t>(next);
    }
}

void SpriteAnimationAuthoringModel::normalizeDraft() noexcept
{
    _draft.columns = std::clamp(_draft.columns, 1u, kMaxGridAxis);
    _draft.rows = std::clamp(_draft.rows, 1u, kMaxGridAxis);
    _draft.frameDurationMs = std::clamp(
        _draft.frameDurationMs, 1u, kMaxDurationMs);
    const std::uint32_t cells = cellCount();
    _draft.firstFrame = std::min(_draft.firstFrame, cells - 1u);
    _draft.frameCount = std::clamp(
        _draft.frameCount, 1u, cells - _draft.firstFrame);
}

void SpriteAnimationAuthoringModel::resetPlayhead() noexcept
{
    _currentFrameOffset = 0u;
    _elapsedMicroseconds = 0u;
    _finished = false;
}

} // namespace ayt::ay2d::editor

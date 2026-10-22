#pragma once

#include <cmath>
#include <cstdint>
#include <limits>

namespace ayt::ay2d::editor {

/// Keeps sub-millisecond editor-frame time until it reaches a whole millisecond.
/// Shared by AY2D's standalone tilemap editor and AYEditor's tilemap canvas.
/// The author model consumes elapsed milliseconds; this preview-only clock does
/// not change the saved map or the runtime animation table.
class TilemapPreviewClock {
public:
    [[nodiscard]] uint64_t elapsedMs() const noexcept { return _elapsedMs; }

    // Returns true only when the visible animation time can have advanced.
    bool advance(float seconds) noexcept {
        if (!(seconds > 0.0f) || !std::isfinite(seconds)
            || _elapsedMs == std::numeric_limits<uint64_t>::max())
            return false;
        const double total = _fractionMs + static_cast<double>(seconds) * 1000.0;
        const double remaining = static_cast<double>(
            std::numeric_limits<uint64_t>::max() - _elapsedMs);
        if (!std::isfinite(total) || total >= remaining) {
            _elapsedMs = std::numeric_limits<uint64_t>::max();
            _fractionMs = 0.0;
            return true;
        }
        const double whole = std::floor(total);
        _fractionMs = total - whole;
        if (whole < 1.0) return false;
        _elapsedMs += static_cast<uint64_t>(whole);
        return true;
    }

private:
    uint64_t _elapsedMs = 0u;
    double _fractionMs = 0.0;
};

} // namespace ayt::ay2d::editor

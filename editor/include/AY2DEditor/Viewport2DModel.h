#pragma once

#include <AYMath/MathTypes.h>

#include <cstdint>

namespace ayt::ay2d::editor {

struct TileCell {
    int32_t x = 0;
    int32_t y = 0;

    bool operator==(const TileCell&) const = default;
};

// UI-independent orthographic canvas math. Screen coordinates are top-left
// origin and world coordinates are Y-up, matching AY2D's runtime convention.
class Viewport2DModel {
public:
    void setViewport(uint32_t widthPx, uint32_t heightPx) noexcept;
    // Non-finite inputs are rejected without changing the current view.
    void setCamera(ayt::math::FVector2 center,
                   float verticalWorldSize) noexcept;
    // Reject non-finite grid sizes and origin without changing the grid.
    void setGrid(float tileWidth, float tileHeight,
                 ayt::math::FVector2 origin = {0.0f, 0.0f}) noexcept;

    [[nodiscard]] ayt::math::FVector2 screenToWorld(
        ayt::math::FVector2 screen) const noexcept;
    [[nodiscard]] ayt::math::FVector2 worldToScreen(
        ayt::math::FVector2 world) const noexcept;
    // Invalid/non-finite or unrepresentable input returns (INT32_MIN,
    // INT32_MIN), outside every editor document's nonnegative grid.
    [[nodiscard]] TileCell worldToCell(
        ayt::math::FVector2 world) const noexcept;

    // Invalid or unrepresentable changes leave the view unchanged.
    void panPixels(float dx, float dy) noexcept;
    // Keeps the anchor fixed when the resulting center is representable.
    void zoomAt(float factor, ayt::math::FVector2 screenAnchor) noexcept;

    [[nodiscard]] ayt::math::FVector2 center() const noexcept {
        return {static_cast<float>(_centerX), static_cast<float>(_centerY)};
    }
    // Difference between the precise center and center() for float render transforms.
    [[nodiscard]] ayt::math::FVector2 centerRoundingOffset() const noexcept;
    [[nodiscard]] float verticalWorldSize() const noexcept { return _viewHeight; }

private:
    uint32_t _widthPx = 1;
    uint32_t _heightPx = 1;
    double _centerX = 0.0;
    double _centerY = 0.0;
    float _viewHeight = 720.0f;
    ayt::math::FVector2 _gridSize{32.0f, 32.0f};
    ayt::math::FVector2 _gridOrigin{0.0f, 0.0f};
};

} // namespace ayt::ay2d::editor

#include <AY2DEditor/Viewport2DModel.h>
#include <AY2D/TileMath.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace ayt::ay2d::editor {

void Viewport2DModel::setViewport(uint32_t widthPx,
                                  uint32_t heightPx) noexcept
{
    _widthPx = std::max(1u, widthPx);
    _heightPx = std::max(1u, heightPx);
}

void Viewport2DModel::setCamera(ayt::math::FVector2 center,
                                float verticalWorldSize) noexcept
{
    if (!std::isfinite(center.x) || !std::isfinite(center.y)
        || !std::isfinite(verticalWorldSize)) return;
    _center = center;
    _viewHeight = std::max(0.001f, verticalWorldSize);
}

void Viewport2DModel::setGrid(float tileWidth, float tileHeight,
                              ayt::math::FVector2 origin) noexcept
{
    if (!std::isfinite(tileWidth) || !std::isfinite(tileHeight)
        || !std::isfinite(origin.x) || !std::isfinite(origin.y)) return;
    _gridSize.x = std::max(0.001f, tileWidth);
    _gridSize.y = std::max(0.001f, tileHeight);
    _gridOrigin = origin;
}

ayt::math::FVector2 Viewport2DModel::screenToWorld(
    ayt::math::FVector2 screen) const noexcept
{
    const float unitsPerPixel = _viewHeight / static_cast<float>(_heightPx);
    return {
        _center.x + (screen.x - static_cast<float>(_widthPx) * 0.5f)
            * unitsPerPixel,
        _center.y - (screen.y - static_cast<float>(_heightPx) * 0.5f)
            * unitsPerPixel};
}

ayt::math::FVector2 Viewport2DModel::worldToScreen(
    ayt::math::FVector2 world) const noexcept
{
    const float pixelsPerUnit = static_cast<float>(_heightPx) / _viewHeight;
    return {
        static_cast<float>(_widthPx) * 0.5f
            + (world.x - _center.x) * pixelsPerUnit,
        static_cast<float>(_heightPx) * 0.5f
            - (world.y - _center.y) * pixelsPerUnit};
}

TileCell Viewport2DModel::worldToCell(
    ayt::math::FVector2 world) const noexcept
{
    TileCoord cell;
    if (!ayt::ay2d::tryWorldToCell(world, _gridOrigin,
                                   _gridSize.x, _gridSize.y, cell)) {
        constexpr int32_t invalid = (std::numeric_limits<int32_t>::min)();
        return {invalid, invalid};
    }
    return {cell.x, cell.y};
}

void Viewport2DModel::panPixels(float dx, float dy) noexcept
{
    if (!std::isfinite(dx) || !std::isfinite(dy)) return;
    const float unitsPerPixel = _viewHeight / static_cast<float>(_heightPx);
    const double nextX = static_cast<double>(_center.x)
        - static_cast<double>(dx) * unitsPerPixel;
    const double nextY = static_cast<double>(_center.y)
        + static_cast<double>(dy) * unitsPerPixel;
    const double floatMax = (std::numeric_limits<float>::max)();
    if (!std::isfinite(nextX) || !std::isfinite(nextY)
        || std::abs(nextX) > floatMax || std::abs(nextY) > floatMax) return;
    _center = {static_cast<float>(nextX), static_cast<float>(nextY)};
}

void Viewport2DModel::zoomAt(float factor,
                             ayt::math::FVector2 screenAnchor) noexcept
{
    if (!std::isfinite(factor) || factor <= 0.0f
        || !std::isfinite(screenAnchor.x)
        || !std::isfinite(screenAnchor.y)) return;
    const ayt::math::FVector2 before = screenToWorld(screenAnchor);
    const float oldHeight = _viewHeight;
    _viewHeight = std::clamp(oldHeight / factor, 0.001f, 10000000.0f);
    const ayt::math::FVector2 after = screenToWorld(screenAnchor);
    const ayt::math::FVector2 nextCenter = _center + before - after;
    if (!std::isfinite(nextCenter.x) || !std::isfinite(nextCenter.y)) {
        _viewHeight = oldHeight;
        return;
    }
    _center = nextCenter;
}

} // namespace ayt::ay2d::editor

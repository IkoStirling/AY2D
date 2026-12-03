#include <AY2DEditor/Viewport2DModel.h>
#include <AY2D/TileMath.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace ayt::ay2d::editor {
namespace {

bool representableCenter(double x, double y) noexcept
{
    constexpr double maxCoordinate = (std::numeric_limits<float>::max)();
    return std::abs(x) <= maxCoordinate && std::abs(y) <= maxCoordinate;
}

} // namespace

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
    _centerX = center.x;
    _centerY = center.y;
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
    const double unitsPerPixel = static_cast<double>(_viewHeight) / _heightPx;
    return {
        static_cast<float>(_centerX + (screen.x - _widthPx * 0.5) * unitsPerPixel),
        static_cast<float>(_centerY - (screen.y - _heightPx * 0.5) * unitsPerPixel)};
}

ayt::math::FVector2 Viewport2DModel::worldToScreen(
    ayt::math::FVector2 world) const noexcept
{
    const double pixelsPerUnit = static_cast<double>(_heightPx) / _viewHeight;
    return {
        static_cast<float>(_widthPx * 0.5 + (world.x - _centerX) * pixelsPerUnit),
        static_cast<float>(_heightPx * 0.5 - (world.y - _centerY) * pixelsPerUnit)};
}

ayt::math::FVector2 Viewport2DModel::centerRoundingOffset() const noexcept
{
    const auto rounded = center();
    return {static_cast<float>(_centerX - rounded.x),
            static_cast<float>(_centerY - rounded.y)};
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
    const double unitsPerPixel = static_cast<double>(_viewHeight) / _heightPx;
    const double nextX = _centerX - dx * unitsPerPixel;
    const double nextY = _centerY + dy * unitsPerPixel;
    if (!representableCenter(nextX, nextY)) return;
    _centerX = nextX;
    _centerY = nextY;
}

void Viewport2DModel::zoomAt(float factor,
                             ayt::math::FVector2 screenAnchor) noexcept
{
    if (!std::isfinite(factor) || factor <= 0.0f || factor == 1.0f
        || !std::isfinite(screenAnchor.x)
        || !std::isfinite(screenAnchor.y)) return;
    const float nextHeight = std::clamp(_viewHeight / factor, 0.001f, 10000000.0f);
    const double unitsPerPixelChange = (static_cast<double>(_viewHeight) - nextHeight) / _heightPx;
    const double nextX = _centerX + (screenAnchor.x - _widthPx * 0.5) * unitsPerPixelChange;
    const double nextY = _centerY - (screenAnchor.y - _heightPx * 0.5) * unitsPerPixelChange;
    if (!representableCenter(nextX, nextY)) return;
    _centerX = nextX;
    _centerY = nextY;
    _viewHeight = nextHeight;
}

} // namespace ayt::ay2d::editor

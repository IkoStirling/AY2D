#include "TileAtlasImportPreview.h"

#include <AYUI/IRenderBackend.h>

#include <algorithm>

namespace ayt::ay2d::editor {

void TileAtlasImportPreview::setPreview(
    const ayt::ui::ImageTextureHandle& texture,
    uint32_t imageWidth, uint32_t imageHeight,
    uint32_t tileWidth, uint32_t tileHeight,
    uint32_t marginX, uint32_t marginY,
    uint32_t spacingX, uint32_t spacingY,
    uint32_t columns, uint32_t rows)
{
    _texture = texture;
    _imageWidth = imageWidth;
    _imageHeight = imageHeight;
    _tileWidth = tileWidth;
    _tileHeight = tileHeight;
    _marginX = marginX;
    _marginY = marginY;
    _spacingX = spacingX;
    _spacingY = spacingY;
    _columns = columns;
    _rows = rows;
    markDirty();
}

void TileAtlasImportPreview::clearPreview()
{
    _texture = {};
    _imageWidth = _imageHeight = 0u;
    _tileWidth = _tileHeight = 0u;
    _columns = _rows = 0u;
    markDirty();
}

void TileAtlasImportPreview::tick(float /*dt*/)
{
    if (getParent() == nullptr) return;
    const ayt::math::FVector2 parentSize = getParent()->getSize();
    if (getPosition().x != 0.0f || getPosition().y != 0.0f) {
        setPosition({0.0f, 0.0f});
    }
    if (getSize().x != parentSize.x || getSize().y != parentSize.y) {
        setSize(parentSize);
    }
}

void TileAtlasImportPreview::onRender(ayt::ui::IRenderBackend& renderer)
{
    const ayt::math::FRectangle bounds = getWorldBounds();
    renderer.drawRect(bounds, {0.035f, 0.040f, 0.050f, 1.0f});
    renderer.drawBorderRect(bounds, {0.20f, 0.23f, 0.28f, 1.0f}, 1.0f);
    if (!_texture.isValid() || _imageWidth == 0u || _imageHeight == 0u) {
        ayt::ui::IRenderBackend::TextStyle style;
        style.color = {0.48f, 0.53f, 0.61f, 1.0f};
        style.align = ayt::ui::IRenderBackend::TextStyle::Align::Center;
        style.valign = ayt::ui::IRenderBackend::TextStyle::VAlign::Middle;
        renderer.drawText(bounds, L"Choose a PNG tile sheet", 11, style);
        return;
    }

    const float availableWidth = std::max(1.0f, bounds.width() - 8.0f);
    const float availableHeight = std::max(1.0f, bounds.height() - 8.0f);
    const float scale = std::min(
        availableWidth / static_cast<float>(_imageWidth),
        availableHeight / static_cast<float>(_imageHeight));
    const float drawWidth = static_cast<float>(_imageWidth) * scale;
    const float drawHeight = static_cast<float>(_imageHeight) * scale;
    const float left = bounds.minX + (bounds.width() - drawWidth) * 0.5f;
    const float top = bounds.minY + (bounds.height() - drawHeight) * 0.5f;
    const ayt::math::FRectangle imageRect(
        left, top, left + drawWidth, top + drawHeight);
    renderer.drawRect(imageRect, _texture.handle,
                      {0.0f, 0.0f, 1.0f, 1.0f});

    if (_tileWidth == 0u || _tileHeight == 0u
        || _columns == 0u || _rows == 0u) {
        return;
    }
    const float scaleX = drawWidth / static_cast<float>(_imageWidth);
    const float scaleY = drawHeight / static_cast<float>(_imageHeight);
    const ayt::math::FVector4 line{0.30f, 0.78f, 1.0f, 0.76f};
    for (uint32_t row = 0u; row < _rows; ++row) {
        const uint32_t y = _marginY + row * (_tileHeight + _spacingY);
        for (uint32_t col = 0u; col < _columns; ++col) {
            const uint32_t x = _marginX + col * (_tileWidth + _spacingX);
            renderer.drawBorderRect({
                left + static_cast<float>(x) * scaleX,
                top + static_cast<float>(y) * scaleY,
                left + static_cast<float>(x + _tileWidth) * scaleX,
                top + static_cast<float>(y + _tileHeight) * scaleY},
                line, 1.0f);
        }
    }
}

} // namespace ayt::ay2d::editor

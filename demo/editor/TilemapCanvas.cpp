#include "TilemapCanvas.h"

#include "TilemapVisuals.h"

#include <AY2DEditor/TileLineRaster.h>
#include <AY2DEditor/TileRectOutline.h>

#include <AYUI/IRenderBackend.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

namespace ayt::ay2d::editor {
namespace {

ayt::math::FRectangle normalizedRect(ayt::math::FVector2 a,
                                     ayt::math::FVector2 b,
                                     ayt::math::FVector2 offset)
{
    return {
        offset.x + std::min(a.x, b.x),
        offset.y + std::min(a.y, b.y),
        offset.x + std::max(a.x, b.x),
        offset.y + std::max(a.y, b.y)};
}

ayt::math::FRectangle insetRect(const ayt::math::FRectangle& rect,
                                float inset)
{
    return {rect.minX + inset, rect.minY + inset,
            rect.maxX - inset, rect.maxY - inset};
}

ayt::math::FVector4 withAlpha(ayt::math::FVector4 color, float alpha)
{
    color.w = alpha;
    return color;
}

void drawShadowMask(ayt::ui::IRenderBackend& renderer,
                    const ayt::math::FRectangle& cell,
                    uint8_t mask, const ayt::math::FVector4& color)
{
    const float middleX = std::floor(
        (cell.minX + cell.maxX) * 0.5f + 0.5f);
    const float middleY = std::floor(
        (cell.minY + cell.maxY) * 0.5f + 0.5f);
    if ((mask & ShadowMask_TopLeft) != 0u) {
        renderer.drawRect(
            {cell.minX, cell.minY, middleX, middleY}, color);
    }
    if ((mask & ShadowMask_TopRight) != 0u) {
        renderer.drawRect(
            {middleX, cell.minY, cell.maxX, middleY}, color);
    }
    if ((mask & ShadowMask_BottomLeft) != 0u) {
        renderer.drawRect(
            {cell.minX, middleY, middleX, cell.maxY}, color);
    }
    if ((mask & ShadowMask_BottomRight) != 0u) {
        renderer.drawRect(
            {middleX, middleY, cell.maxX, cell.maxY}, color);
    }
}

std::wstring shadowMaskLabel(uint8_t mask)
{
    switch (mask) {
    case ShadowMask_None: return L"CLEAR";
    case ShadowMask_All: return L"FULL";
    case ShadowMask_TopLeft | ShadowMask_TopRight: return L"TOP";
    case ShadowMask_BottomLeft | ShadowMask_BottomRight: return L"BOTTOM";
    case ShadowMask_TopLeft | ShadowMask_BottomLeft: return L"LEFT";
    case ShadowMask_TopRight | ShadowMask_BottomRight: return L"RIGHT";
    case ShadowMask_TopLeft: return L"TOP-LEFT";
    case ShadowMask_TopRight: return L"TOP-RIGHT";
    case ShadowMask_BottomLeft: return L"BOTTOM-LEFT";
    case ShadowMask_BottomRight: return L"BOTTOM-RIGHT";
    case ShadowMask_TopLeft | ShadowMask_BottomRight:
        return L"DIAGONAL \\";
    case ShadowMask_TopRight | ShadowMask_BottomLeft:
        return L"DIAGONAL /";
    case 0x07u: return L"EXCEPT BR";
    case 0x0bu: return L"EXCEPT BL";
    case 0x0du: return L"EXCEPT TR";
    case 0x0eu: return L"EXCEPT TL";
    default: return L"INVALID";
    }
}

} // namespace

TilemapCanvas::TilemapCanvas(TilemapEditorModel& model)
    : _model(model)
{
    setId("tilemap_canvas");
    setLayoutPositionManaged(false);
    setLayoutSizeManaged(false);
    setDisplayListPolicy(ayt::ui::DisplayListPolicy::Immediate);
}

void TilemapCanvas::frameDocument()
{
    const TilemapDocument& doc = _model.document();
    const float mapWidth = static_cast<float>(doc.cols()) * doc.tileWidth();
    const float mapHeight = static_cast<float>(doc.rows()) * doc.tileHeight();
    const float width = std::max(1.0f, getSize().x);
    const float height = std::max(1.0f, getSize().y);
    const float aspect = width / height;
    const float verticalForWidth = mapWidth / std::max(0.01f, aspect);
    _viewport.setCamera({mapWidth * 0.5f, mapHeight * 0.5f},
                        std::max(mapHeight, verticalForWidth) * 1.12f);
    _viewport.setGrid(static_cast<float>(doc.tileWidth()),
                      static_cast<float>(doc.tileHeight()));
    _cameraInitialized = true;
    notifyViewChanged();
    markDirty();
}

ayt::math::FVector2 TilemapCanvas::localPoint(
    ayt::math::FVector2 worldPoint) const
{
    // B-2 (audit 2026-09-14): `_viewport.screenToWorld` is
    // center-relative (subtracts `widthPx*0.5`), so to feed it
    // a world point that maps back to the same screen position
    // we must also subtract the canvas center, not the top-left
    // corner. Previously subtracted `bounds.minX/minY`, which
    // shifted `cellAt()` queries off by `(widthPx/2, heightPx/2)`
    // relative to the rendered map.
    const ayt::math::FRectangle bounds = getWorldBounds();
    const float centerX = (bounds.minX + bounds.maxX) * 0.5f;
    const float centerY = (bounds.minY + bounds.maxY) * 0.5f;
    return {worldPoint.x - centerX, worldPoint.y - centerY};
}

TileCell TilemapCanvas::cellAt(ayt::math::FVector2 worldPoint) const
{
    return _viewport.worldToCell(
        _viewport.screenToWorld(localPoint(worldPoint)));
}

bool TilemapCanvas::isInDocument(TileCell cell) const noexcept
{
    return cell.x >= 0 && cell.y >= 0
        && static_cast<uint32_t>(cell.x) < _model.document().cols()
        && static_cast<uint32_t>(cell.y) < _model.document().rows();
}

uint32_t TilemapCanvas::visibleTileAt(TileCell cell) const noexcept
{
    if (!isInDocument(cell)) {
        return _model.document().defaultTileId();
    }
    const TilemapDocument& document = _model.document();
    uint32_t result = document.defaultTileId();
    for (size_t layer = 0u; layer < document.layerCount(); ++layer) {
        if (!document.layers()[layer].visible) {
            continue;
        }
        const uint32_t candidate = document.tileAtLayer(
            layer, static_cast<uint32_t>(cell.x),
            static_cast<uint32_t>(cell.y));
        if (candidate != document.defaultTileId()) {
            result = candidate;
        }
    }
    return result;
}

bool TilemapCanvas::tileTextureVisual(
    uint32_t tileId, ayt::ui::ImageTextureHandle& texture,
    ayt::math::FRectangle& uv) const noexcept
{
    if (_atlasTextures == nullptr) return false;
    const TilemapDocument& document = _model.document();
    const TileAssetEntry* asset = document.tileAsset(tileId);
    if (asset == nullptr || asset->atlasId == 0u) return false;
    const TileAtlasSource* atlas = document.tileAtlas(asset->atlasId);
    const auto found = _atlasTextures->find(asset->atlasId);
    if (atlas == nullptr || atlas->imageWidth == 0u
        || atlas->imageHeight == 0u || found == _atlasTextures->end()
        || !found->second.isValid()) {
        return false;
    }
    texture = found->second;
    uv = atlasTileUv(*asset, *atlas);
    return true;
}

TileCell TilemapCanvas::clampToDocument(TileCell cell) const noexcept
{
    const TilemapDocument& doc = _model.document();
    if (doc.cols() == 0u || doc.rows() == 0u) {
        return {-1, -1};
    }
    cell.x = std::clamp(cell.x, 0, static_cast<int>(doc.cols()) - 1);
    cell.y = std::clamp(cell.y, 0, static_cast<int>(doc.rows()) - 1);
    return cell;
}

void TilemapCanvas::applyCell(TileCell cell)
{
    if (!isInDocument(cell) || cell == _lastPainted) {
        return;
    }
    _model.applyAt(static_cast<uint32_t>(cell.x),
                   static_cast<uint32_t>(cell.y));
    _lastPainted = cell;
    markDirty();
}

void TilemapCanvas::applyStrokeSegment(TileCell from, TileCell to)
{
    if (!isInDocument(to)) {
        return;
    }
    if (!isInDocument(from)) {
        applyCell(to);
        return;
    }

    int x = from.x;
    int y = from.y;
    const int dx = std::abs(to.x - from.x);
    const int sx = from.x < to.x ? 1 : -1;
    const int dy = -std::abs(to.y - from.y);
    const int sy = from.y < to.y ? 1 : -1;
    int error = dx + dy;
    while (true) {
        applyCell({x, y});
        if (x == to.x && y == to.y) {
            break;
        }
        const int doubled = error * 2;
        if (doubled >= dy) {
            error += dy;
            x += sx;
        }
        if (doubled <= dx) {
            error += dx;
            y += sy;
        }
    }
}

void TilemapCanvas::notifyViewChanged()
{
    if (!_onViewChanged) {
        return;
    }
    const float canvasHeight = std::max(1.0f, getSize().y);
    const float zoomPercent =
        canvasHeight / _viewport.verticalWorldSize() * 100.0f;
    _onViewChanged(zoomPercent);
}

void TilemapCanvas::updateHover(ayt::math::FVector2 worldPoint)
{
    const TileCell next = cellAt(worldPoint);
    if (next == _hover) {
        return;
    }
    _hover = next;
    if (_onHoverChanged) {
        _onHoverChanged(_hover);
    }
    markDirty();
}

bool TilemapCanvas::onMouseButtonDown(const ayt::ui::UIMouseEvent& event)
{
    if (!std::isfinite(event.mousePos.x)
        || !std::isfinite(event.mousePos.y)) return false;
    _lastPointer = event.mousePos;
    updateHover(event.mousePos);
    if (_colorSampling && event.mouseButton == 0 && isInDocument(_hover)) {
        _colorSampling = false;
        if (_onColorSampled) {
            _onColorSampled(tileAuthoredTint(
                _model.document(), visibleTileAt(_hover)));
        }
        markDirty();
        return true;
    }
    if (event.mouseButton == 2
        || (event.mouseButton == 0 && _spacePan)) {
        _panning = true;
        _panButton = event.mouseButton;
        return true;
    }
    if (event.mouseButton == 1 && isInDocument(_hover)) {
        if (_model.tool() == PaintTool::Shadow
            || _model.tool() == PaintTool::ShadowFill
            || _model.tool() == PaintTool::ShadowRectangle) {
            const uint8_t picked = _model.document().shadowMaskAt(
                static_cast<uint32_t>(_hover.x),
                static_cast<uint32_t>(_hover.y));
            _model.setSelectedShadowMask(picked);
            if (_onShadowMaskPicked) _onShadowMaskPicked(picked);
            markDirty();
            return true;
        }
        const uint32_t picked = visibleTileAt(_hover);
        _model.setSelectedTileId(picked);
        if (_onTilePicked) {
            _onTilePicked(picked);
        }
        return true;
    }
    if (event.mouseButton != 0 || !isInDocument(_hover)) {
        return false;
    }

    _lastPainted = {-1, -1};
    if (_model.tool() == PaintTool::Selection) {
        const TileRegionSelection& selection = _model.selection();
        _selectionMoving = selection.contains(
            static_cast<uint32_t>(_hover.x),
            static_cast<uint32_t>(_hover.y));
        _selectionDrawing = !_selectionMoving;
        _selectionStart = _hover;
        _selectionCurrent = _hover;
        markDirty();
        return true;
    }
    if (_model.tool() == PaintTool::FloodFill
        || _model.tool() == PaintTool::TerrainFill
        || _model.tool() == PaintTool::ShadowFill) {
        _model.applyAt(static_cast<uint32_t>(_hover.x),
                       static_cast<uint32_t>(_hover.y));
        if (_onEdited) {
            _onEdited();
        }
        markDirty();
        return true;
    }
    _model.beginGesture();
    if (_model.tool() == PaintTool::Rectangle
        || _model.tool() == PaintTool::RectangleOutline
        || _model.tool() == PaintTool::TerrainRectangle
        || _model.tool() == PaintTool::TerrainRectangleOutline
        || _model.tool() == PaintTool::ShadowRectangle) {
        _rectangleDrawing = true;
        _rectangleStart = _hover;
        _rectangleCurrent = _hover;
        markDirty();
        return true;
    }
    if (_model.tool() == PaintTool::Line
        || _model.tool() == PaintTool::TerrainLine) {
        _lineDrawing = true;
        _lineStart = _hover;
        _lineCurrent = _hover;
        markDirty();
        return true;
    }
    _drawing = true;
    applyCell(_hover);
    return true;
}

bool TilemapCanvas::onMouseMove(const ayt::ui::UIMouseEvent& event)
{
    if (!std::isfinite(event.mousePos.x)
        || !std::isfinite(event.mousePos.y)) return false;
    if (_panning) {
        _viewport.panPixels(event.mousePos.x - _lastPointer.x,
                            event.mousePos.y - _lastPointer.y);
        _lastPointer = event.mousePos;
        updateHover(event.mousePos);
        notifyViewChanged();
        markDirty();
        return true;
    }
    updateHover(event.mousePos);
    constexpr int32_t invalid = (std::numeric_limits<int32_t>::min)();
    if (_hover.x == invalid && _hover.y == invalid) return false;
    _lastPointer = event.mousePos;
    if (_rectangleDrawing) {
        _rectangleCurrent = clampToDocument(_hover);
        markDirty();
        return true;
    }
    if (_lineDrawing) {
        _lineCurrent = clampToDocument(_hover);
        markDirty();
        return true;
    }
    if (_selectionDrawing || _selectionMoving) {
        _selectionCurrent = clampToDocument(_hover);
        markDirty();
        return true;
    }
    if (_drawing) {
        applyStrokeSegment(_lastPainted, _hover);
        return true;
    }
    return isInDocument(_hover);
}

bool TilemapCanvas::onMouseButtonUp(const ayt::ui::UIMouseEvent& event)
{
    if (event.mouseButton == _panButton && _panning) {
        _panning = false;
        _panButton = -1;
        return true;
    }
    if (event.mouseButton == 0 && _drawing) {
        _drawing = false;
        const bool changed = _model.endGesture();
        _lastPainted = {-1, -1};
        if (changed && _onEdited) {
            _onEdited();
        }
        return true;
    }
    if (event.mouseButton == 0 && _rectangleDrawing) {
        _rectangleDrawing = false;
        const TileCell end = clampToDocument(_rectangleCurrent);
        if (_model.tool() == PaintTool::ShadowRectangle) {
            _model.applyShadowRectangle(
                static_cast<uint32_t>(_rectangleStart.x),
                static_cast<uint32_t>(_rectangleStart.y),
                static_cast<uint32_t>(end.x),
                static_cast<uint32_t>(end.y));
        } else if (_model.tool() == PaintTool::TerrainRectangleOutline) {
            _model.applyTerrainRectangleOutline(
                static_cast<uint32_t>(_rectangleStart.x),
                static_cast<uint32_t>(_rectangleStart.y),
                static_cast<uint32_t>(end.x),
                static_cast<uint32_t>(end.y));
        } else if (_model.tool() == PaintTool::RectangleOutline) {
            _model.applyRectangleOutline(
                static_cast<uint32_t>(_rectangleStart.x),
                static_cast<uint32_t>(_rectangleStart.y),
                static_cast<uint32_t>(end.x),
                static_cast<uint32_t>(end.y));
        } else if (_model.tool() == PaintTool::TerrainRectangle) {
            _model.applyTerrainRectangle(
                static_cast<uint32_t>(_rectangleStart.x),
                static_cast<uint32_t>(_rectangleStart.y),
                static_cast<uint32_t>(end.x),
                static_cast<uint32_t>(end.y));
        } else {
            _model.applyRectangle(
                static_cast<uint32_t>(_rectangleStart.x),
                static_cast<uint32_t>(_rectangleStart.y),
                static_cast<uint32_t>(end.x),
                static_cast<uint32_t>(end.y));
        }
        const bool changed = _model.endGesture();
        _rectangleStart = {-1, -1};
        _rectangleCurrent = {-1, -1};
        if (changed && _onEdited) {
            _onEdited();
        }
        markDirty();
        return true;
    }
    if (event.mouseButton == 0 && _lineDrawing) {
        _lineDrawing = false;
        const TileCell end = clampToDocument(_lineCurrent);
        if (_model.tool() == PaintTool::TerrainLine) {
            _model.applyTerrainLine(
                static_cast<uint32_t>(_lineStart.x),
                static_cast<uint32_t>(_lineStart.y),
                static_cast<uint32_t>(end.x),
                static_cast<uint32_t>(end.y));
        } else {
            _model.applyLine(
                static_cast<uint32_t>(_lineStart.x),
                static_cast<uint32_t>(_lineStart.y),
                static_cast<uint32_t>(end.x),
                static_cast<uint32_t>(end.y));
        }
        const bool changed = _model.endGesture();
        _lineStart = {-1, -1};
        _lineCurrent = {-1, -1};
        if (changed && _onEdited) _onEdited();
        markDirty();
        return true;
    }
    if (event.mouseButton == 0
        && (_selectionDrawing || _selectionMoving)) {
        const bool moving = _selectionMoving;
        _selectionDrawing = false;
        _selectionMoving = false;
        const TileCell end = clampToDocument(_selectionCurrent);
        bool changed = false;
        if (moving) {
            changed = _model.moveSelection(
                end.x - _selectionStart.x,
                end.y - _selectionStart.y);
            if (changed && _onEdited) _onEdited();
        } else {
            changed = _model.setSelection(
                static_cast<uint32_t>(_selectionStart.x),
                static_cast<uint32_t>(_selectionStart.y),
                static_cast<uint32_t>(end.x),
                static_cast<uint32_t>(end.y));
        }
        _selectionStart = {-1, -1};
        _selectionCurrent = {-1, -1};
        markDirty();
        return changed || moving;
    }
    return false;
}

bool TilemapCanvas::onMouseWheel(const ayt::ui::UIMouseWheelEvent& event)
{
    if (!std::isfinite(event.mousePos.x)
        || !std::isfinite(event.mousePos.y)
        || !std::isfinite(event.deltaY)) return false;
    const float steps = -event.deltaY / 40.0f;
    _viewport.zoomAt(std::pow(1.1f, steps), localPoint(event.mousePos));
    updateHover(event.mousePos);
    notifyViewChanged();
    markDirty();
    return true;
}

void TilemapCanvas::onMouseLeave()
{
    if (_drawing || _panning || _rectangleDrawing || _lineDrawing
        || _selectionDrawing || _selectionMoving) {
        return;
    }
    _hover = {-1, -1};
    if (_onHoverChanged) {
        _onHoverChanged(_hover);
    }
    markDirty();
}

ayt::ui::UiCursorHint TilemapCanvas::getCursorHint() const
{
    if (_panning || _selectionMoving) {
        return ayt::ui::UiCursorHint::Move;
    }
    if (_model.tool() == PaintTool::Selection && isInDocument(_hover)
        && _model.selection().contains(
            static_cast<uint32_t>(_hover.x),
            static_cast<uint32_t>(_hover.y))) {
        return ayt::ui::UiCursorHint::Move;
    }
    return (_spacePan || _colorSampling)
        ? ayt::ui::UiCursorHint::Hand
        : ayt::ui::UiCursorHint::Default;
}

void TilemapCanvas::tick(float dt)
{
    Widget::tick(dt);
    if (_animationPreviewEnabled && !_model.document().animations().empty()
        && dt > 0.0f) {
        _animationElapsedMs += static_cast<uint64_t>(dt * 1000.0f);
        markDirty();
    }
    if (getParent() == nullptr) {
        return;
    }
    const ayt::math::FVector2 parentSize = getParent()->getSize();
    if (getPosition().x != 0.0f || getPosition().y != 0.0f) {
        setPosition({0.0f, 0.0f});
    }
    if (getSize().x != parentSize.x || getSize().y != parentSize.y) {
        setSize(parentSize);
    }
    if (_lastCanvasSize.x != getSize().x || _lastCanvasSize.y != getSize().y) {
        _lastCanvasSize = getSize();
        _viewport.setViewport(
            static_cast<uint32_t>(std::max(1.0f, getSize().x)),
            static_cast<uint32_t>(std::max(1.0f, getSize().y)));
        if (!_cameraInitialized) {
            frameDocument();
        } else {
            notifyViewChanged();
        }
    }
}

void TilemapCanvas::onRender(ayt::ui::IRenderBackend& renderer)
{
    const ayt::math::FRectangle bounds = getWorldBounds();
    renderer.drawGradientRect(
        bounds,
        {0.055f, 0.061f, 0.075f, 1.0f},
        {0.078f, 0.086f, 0.102f, 1.0f});
    renderer.pushClip(bounds);

    const auto drawToolMode = [&]() {
        std::wstring text;
        ayt::math::FVector4 border{0.30f, 0.62f, 0.92f, 1.0f};
        switch (_model.tool()) {
        case PaintTool::Selection:
            text = L"SELECT  ·  drag to select or move";
            border = {0.30f, 0.82f, 0.95f, 1.0f};
            break;
        case PaintTool::Pencil:
            text = L"PENCIL  ·  paints Tile "
                + std::to_wstring(_model.selectedTileId());
            break;
        case PaintTool::Eraser:
            text = L"ERASER  ·  clears cells";
            border = {1.0f, 0.53f, 0.23f, 1.0f};
            break;
        case PaintTool::FloodFill:
            text = L"FILL  ·  paints Tile "
                + std::to_wstring(_model.selectedTileId());
            break;
        case PaintTool::Rectangle:
            text = L"RECTANGLE  ·  paints Tile "
                + std::to_wstring(_model.selectedTileId());
            break;
        case PaintTool::RectangleOutline:
            text = L"OUTLINE  ·  paints Tile "
                + std::to_wstring(_model.selectedTileId());
            break;
        case PaintTool::Line:
            text = L"LINE  ·  paints Tile "
                + std::to_wstring(_model.selectedTileId());
            break;
        case PaintTool::Terrain:
            text = L"TERRAIN  ·  rule "
                + std::to_wstring(_model.selectedTerrainId());
            break;
        case PaintTool::TerrainFill:
            text = L"TERRAIN FILL  ·  rule "
                + std::to_wstring(_model.selectedTerrainId());
            break;
        case PaintTool::TerrainLine:
            text = L"TERRAIN LINE  ·  rule "
                + std::to_wstring(_model.selectedTerrainId());
            break;
        case PaintTool::TerrainRectangle:
            text = L"TERRAIN RECTANGLE  ·  rule "
                + std::to_wstring(_model.selectedTerrainId());
            break;
        case PaintTool::TerrainRectangleOutline:
            text = L"TERRAIN OUTLINE  ·  rule "
                + std::to_wstring(_model.selectedTerrainId());
            break;
        case PaintTool::Stamp:
            text = L"STAMP  ·  pattern "
                + std::to_wstring(_model.selectedStampId());
            break;
        case PaintTool::Shadow:
            text = L"SHADOW  ·  "
                + shadowMaskLabel(_model.selectedShadowMask());
            border = {0.70f, 0.48f, 0.94f, 1.0f};
            break;
        case PaintTool::ShadowFill:
            text = L"SHADOW FILL  ·  "
                + shadowMaskLabel(_model.selectedShadowMask());
            border = {0.70f, 0.48f, 0.94f, 1.0f};
            break;
        case PaintTool::ShadowRectangle:
            text = L"SHADOW RECTANGLE  ·  "
                + shadowMaskLabel(_model.selectedShadowMask());
            border = {0.70f, 0.48f, 0.94f, 1.0f};
            break;
        }
        const float width = _model.tool() == PaintTool::Eraser
            ? 194.0f : 224.0f;
        const ayt::math::FRectangle badge{
            bounds.minX + 12.0f, bounds.minY + 12.0f,
            bounds.minX + 12.0f + width, bounds.minY + 42.0f};
        renderer.drawRoundedRect(
            badge, {0.035f, 0.041f, 0.052f, 0.94f}, 5.0f);
        renderer.drawBorderRect(badge, border, 1.0f);
        ayt::ui::IRenderBackend::TextStyle style;
        style.color = border;
        style.bold = true;
        style.align = ayt::ui::IRenderBackend::TextStyle::Align::Center;
        style.valign = ayt::ui::IRenderBackend::TextStyle::VAlign::Middle;
        renderer.drawText(badge, text, 12, style);
    };

    const TilemapDocument& doc = _model.document();
    if (doc.cols() == 0u || doc.rows() == 0u) {
        drawToolMode();
        renderer.popClip();
        return;
    }
    // B-2 (audit 2026-09-14): `_viewport.worldToScreen` returns
    // center-relative screen coordinates, so the offset that
    // converts them back to the canvas's top-left pixel space
    // must be the canvas center — not the top-left corner.
    // Previously used `(minX, minY)`, shifting the rendered map
    // off by `(widthPx/2, heightPx/2)` and breaking alignment
    // with `cellAt()` queries.
    const ayt::math::FVector2 offset{
        (bounds.minX + bounds.maxX) * 0.5f,
        (bounds.minY + bounds.maxY) * 0.5f};
    const float tw = static_cast<float>(doc.tileWidth());
    const float th = static_cast<float>(doc.tileHeight());
    const ayt::math::FVector2 mapTopLeft = _viewport.worldToScreen(
        {0.0f, static_cast<float>(doc.rows()) * th});
    const ayt::math::FVector2 mapBottomRight = _viewport.worldToScreen(
        {static_cast<float>(doc.cols()) * tw, 0.0f});
    const ayt::math::FRectangle mapRect = normalizedRect(
        mapTopLeft, mapBottomRight, offset);
    renderer.drawRoundedRect(
        {mapRect.minX + 7.0f, mapRect.minY + 9.0f,
         mapRect.maxX + 7.0f, mapRect.maxY + 9.0f},
        {0.015f, 0.018f, 0.024f, 0.55f}, 5.0f);
    renderer.drawRect(mapRect, {0.105f, 0.115f, 0.135f, 1.0f});

    const float cellWidthPx = std::abs(
        _viewport.worldToScreen({tw, 0.0f}).x
        - _viewport.worldToScreen({0.0f, 0.0f}).x);
    const float cellHeightPx = std::abs(
        _viewport.worldToScreen({0.0f, th}).y
        - _viewport.worldToScreen({0.0f, 0.0f}).y);

    if (cellWidthPx < 3.0f || cellHeightPx < 3.0f) {
        renderer.drawBorderRect(
            mapRect, {0.30f, 0.50f, 0.76f, 1.0f}, 1.0f);
        ayt::ui::IRenderBackend::TextStyle overviewStyle;
        overviewStyle.color = {0.72f, 0.76f, 0.82f, 1.0f};
        overviewStyle.align =
            ayt::ui::IRenderBackend::TextStyle::Align::Center;
        overviewStyle.valign =
            ayt::ui::IRenderBackend::TextStyle::VAlign::Middle;
        renderer.drawText(
            mapRect, L"Tilemap overview — zoom in to edit", 13,
            overviewStyle);
        drawToolMode();
        renderer.popClip();
        return;
    }

    const ayt::math::FVector2 worldTL = _viewport.screenToWorld({0.0f, 0.0f});
    const ayt::math::FVector2 worldBR = _viewport.screenToWorld(
        {getSize().x, getSize().y});
    const int minCol = std::max(0, static_cast<int>(std::floor(worldTL.x / tw)));
    const int maxCol = std::min(static_cast<int>(doc.cols()) - 1,
        static_cast<int>(std::floor(worldBR.x / tw)));
    const int minRow = std::max(0, static_cast<int>(std::floor(worldBR.y / th)));
    const int maxRow = std::min(static_cast<int>(doc.rows()) - 1,
        static_cast<int>(std::floor(worldTL.y / th)));

    for (int row = minRow; row <= maxRow; ++row) {
        for (int col = minCol; col <= maxCol; ++col) {
            const ayt::math::FVector2 a = _viewport.worldToScreen(
                {static_cast<float>(col) * tw,
                 static_cast<float>(row + 1) * th});
            const ayt::math::FVector2 b = _viewport.worldToScreen(
                {static_cast<float>(col + 1) * tw,
                 static_cast<float>(row) * th});
            ayt::math::FRectangle cell = normalizedRect(a, b, offset);
            uint32_t tileId = doc.defaultTileId();
            bool texturedTile = false;
            const ayt::math::FVector4 background = ((row + col) & 1) == 0
                ? ayt::math::FVector4{0.105f, 0.115f, 0.135f, 1.0f}
                : ayt::math::FVector4{0.112f, 0.122f, 0.143f, 1.0f};
            const float inset = cellWidthPx >= 8.0f
                && cellHeightPx >= 8.0f ? 0.6f : 0.0f;
            renderer.drawRoundedRect(insetRect(cell, inset), background,
                                     inset > 0.0f ? 1.5f : 0.0f);
            for (size_t layer = 0u; layer < doc.layerCount(); ++layer) {
                if (!doc.layers()[layer].visible) {
                    continue;
                }
                const uint32_t layerTile = doc.tileAtLayer(
                    layer, static_cast<uint32_t>(col),
                    static_cast<uint32_t>(row));
                if (layerTile == doc.defaultTileId()) {
                    continue;
                }
                tileId = _animationPreviewEnabled
                    ? _model.animationPreviewTileId(
                        layerTile, _animationElapsedMs)
                    : layerTile;
                ayt::ui::ImageTextureHandle texture;
                ayt::math::FRectangle uv;
                if (tileTextureVisual(tileId, texture, uv)) {
                    renderer.addTexturedQuad(
                        insetRect(cell, inset), texture.handle, uv,
                        tileRenderTint(doc, tileId));
                    texturedTile = true;
                } else {
                    renderer.drawRoundedRect(
                        insetRect(cell, inset),
                        tilePreviewColor(doc, tileId),
                        inset > 0.0f ? 1.5f : 0.0f);
                    texturedTile = false;
                }
            }
            if (_showShadows) {
                drawShadowMask(renderer, cell,
                    doc.shadowMaskAt(static_cast<uint32_t>(col),
                                     static_cast<uint32_t>(row)),
                    unpackPreviewColor(doc.shadowColor()));
            }
            const bool isDefault = tileId == doc.defaultTileId();
            if (_showGrid && cellWidthPx >= 9.0f && cellHeightPx >= 9.0f) {
                renderer.drawBorderRect(
                    cell, {0.035f, 0.040f, 0.050f, 0.52f}, 1.0f);
            }
            if (_showCollision && doc.collisionFlagsFor(tileId) != 0u) {
                const float marker = std::min(9.0f, cell.height() * 0.30f);
                renderer.drawRoundedRect(
                    {cell.minX + 3.0f, cell.minY + 3.0f,
                     cell.minX + 3.0f + marker,
                     cell.minY + 3.0f + marker},
                    {0.96f, 0.27f, 0.25f, 0.96f}, 2.0f);
            }
            if (doc.animations().contains(tileId)) {
                const float marker = std::min(9.0f, cell.height() * 0.30f);
                renderer.drawRoundedRect(
                    {cell.maxX - marker - 3.0f, cell.minY + 3.0f,
                     cell.maxX - 3.0f, cell.minY + 3.0f + marker},
                    {1.0f, 0.68f, 0.18f, 0.96f}, 2.0f);
            }
            if (doc.terrainAt(static_cast<uint32_t>(col),
                              static_cast<uint32_t>(row)) != 0u
                && cellWidthPx >= 14.0f && cellHeightPx >= 14.0f) {
                const float marker = std::min(7.0f, cell.height() * 0.22f);
                renderer.drawRoundedRect(
                    {cell.minX + 3.0f, cell.maxY - marker - 3.0f,
                     cell.minX + marker + 3.0f, cell.maxY - 3.0f},
                    {0.20f, 0.86f, 0.70f, 0.96f}, marker * 0.5f);
            }
            if (!isDefault && !texturedTile && cellWidthPx >= 46.0f
                && cellHeightPx >= 34.0f) {
                ayt::ui::IRenderBackend::TextStyle idStyle;
                idStyle.color = {0.98f, 0.98f, 1.0f, 0.88f};
                idStyle.align =
                    ayt::ui::IRenderBackend::TextStyle::Align::Center;
                idStyle.valign =
                    ayt::ui::IRenderBackend::TextStyle::VAlign::Middle;
                renderer.drawText(cell, std::to_wstring(tileId), 12, idStyle);
            }
        }
    }
    renderer.drawBorderRect(
        mapRect, {0.31f, 0.52f, 0.79f, 0.92f}, 1.0f);

    TileRegionSelection shownSelection = _model.selection();
    if (_selectionDrawing && isInDocument(_selectionStart)
        && isInDocument(_selectionCurrent)) {
        shownSelection = {
            static_cast<uint32_t>(std::min(
                _selectionStart.x, _selectionCurrent.x)),
            static_cast<uint32_t>(std::min(
                _selectionStart.y, _selectionCurrent.y)),
            static_cast<uint32_t>(std::max(
                _selectionStart.x, _selectionCurrent.x)),
            static_cast<uint32_t>(std::max(
                _selectionStart.y, _selectionCurrent.y)),
            true};
    } else if (_selectionMoving && shownSelection.valid
               && isInDocument(_selectionCurrent)) {
        const int dx = _selectionCurrent.x - _selectionStart.x;
        const int dy = _selectionCurrent.y - _selectionStart.y;
        const int firstCol = static_cast<int>(shownSelection.firstCol) + dx;
        const int firstRow = static_cast<int>(shownSelection.firstRow) + dy;
        const int lastCol = static_cast<int>(shownSelection.lastCol) + dx;
        const int lastRow = static_cast<int>(shownSelection.lastRow) + dy;
        if (firstCol >= 0 && firstRow >= 0
            && lastCol < static_cast<int>(doc.cols())
            && lastRow < static_cast<int>(doc.rows())) {
            shownSelection = {
                static_cast<uint32_t>(firstCol),
                static_cast<uint32_t>(firstRow),
                static_cast<uint32_t>(lastCol),
                static_cast<uint32_t>(lastRow), true};
        }
    }
    if (shownSelection.valid) {
        const ayt::math::FVector2 a = _viewport.worldToScreen(
            {static_cast<float>(shownSelection.firstCol) * tw,
             static_cast<float>(shownSelection.lastRow + 1u) * th});
        const ayt::math::FVector2 b = _viewport.worldToScreen(
            {static_cast<float>(shownSelection.lastCol + 1u) * tw,
             static_cast<float>(shownSelection.firstRow) * th});
        const ayt::math::FRectangle selectionRect = normalizedRect(a, b,
                                                                   offset);
        renderer.drawRect(selectionRect, {0.20f, 0.68f, 0.94f, 0.10f});
        renderer.drawBorderRect(
            selectionRect, {0.30f, 0.82f, 1.0f, 1.0f}, 2.0f);
    }

    if (_rectangleDrawing && isInDocument(_rectangleStart)
        && isInDocument(_rectangleCurrent)) {
        const int minX = std::min(_rectangleStart.x, _rectangleCurrent.x);
        const int maxX = std::max(_rectangleStart.x, _rectangleCurrent.x);
        const int minY = std::min(_rectangleStart.y, _rectangleCurrent.y);
        const int maxY = std::max(_rectangleStart.y, _rectangleCurrent.y);
        const ayt::math::FVector2 a = _viewport.worldToScreen(
            {static_cast<float>(minX) * tw,
             static_cast<float>(maxY + 1) * th});
        const ayt::math::FVector2 b = _viewport.worldToScreen(
            {static_cast<float>(maxX + 1) * tw,
             static_cast<float>(minY) * th});
        const ayt::math::FRectangle preview = normalizedRect(a, b, offset);
        uint32_t previewTileId = _model.selectedTileId();
        if (_model.tool() == PaintTool::TerrainRectangle
            || _model.tool() == PaintTool::TerrainRectangleOutline) {
            if (const TerrainDefinition* terrain = doc.terrainDefinition(
                    _model.selectedTerrainId())) {
                previewTileId = terrain->fallbackTileId;
            }
        }
        const ayt::math::FVector4 color =
            _model.tool() == PaintTool::ShadowRectangle
                ? (_model.selectedShadowMask() == ShadowMask_None
                    ? ayt::math::FVector4{0.92f, 0.27f, 0.30f, 1.0f}
                    : unpackPreviewColor(doc.shadowColor()))
                : tilePreviewColor(doc, previewTileId);
        if (_model.tool() == PaintTool::RectangleOutline
            || _model.tool() == PaintTool::TerrainRectangleOutline) {
            forEachTileRectOutlineCell(
                static_cast<uint32_t>(minX), static_cast<uint32_t>(minY),
                static_cast<uint32_t>(maxX), static_cast<uint32_t>(maxY),
                [&](uint32_t col, uint32_t row) {
                    const ayt::math::FVector2 cellA = _viewport.worldToScreen(
                        {static_cast<float>(col) * tw,
                         static_cast<float>(row + 1u) * th});
                    const ayt::math::FVector2 cellB = _viewport.worldToScreen(
                        {static_cast<float>(col + 1u) * tw,
                         static_cast<float>(row) * th});
                    const ayt::math::FRectangle cellRect = normalizedRect(
                        cellA, cellB, offset);
                    if (cellRect.maxX < bounds.minX || cellRect.minX > bounds.maxX
                        || cellRect.maxY < bounds.minY || cellRect.minY > bounds.maxY) {
                        return;
                    }
                    renderer.drawRect(cellRect, withAlpha(color, 0.24f));
                });
        } else {
            renderer.drawRect(preview, withAlpha(color, 0.24f));
        }
        renderer.drawBorderRect(
            preview, {0.48f, 0.76f, 1.0f, 1.0f}, 2.0f);
    } else if (_lineDrawing && isInDocument(_lineStart)
        && isInDocument(_lineCurrent)) {
        uint32_t previewTileId = _model.selectedTileId();
        if (_model.tool() == PaintTool::TerrainLine) {
            if (const TerrainDefinition* terrain = doc.terrainDefinition(
                    _model.selectedTerrainId())) {
                previewTileId = terrain->fallbackTileId;
            }
        }
        const ayt::math::FVector4 color = withAlpha(
            tilePreviewColor(doc, previewTileId), 0.24f);
        forEachTileLineCell(
            static_cast<uint32_t>(_lineStart.x),
            static_cast<uint32_t>(_lineStart.y),
            static_cast<uint32_t>(_lineCurrent.x),
            static_cast<uint32_t>(_lineCurrent.y),
            [&](uint32_t col, uint32_t row) {
                const ayt::math::FVector2 a = _viewport.worldToScreen(
                    {static_cast<float>(col) * tw,
                     static_cast<float>(row + 1u) * th});
                const ayt::math::FVector2 b = _viewport.worldToScreen(
                    {static_cast<float>(col + 1u) * tw,
                     static_cast<float>(row) * th});
                const ayt::math::FRectangle preview = normalizedRect(a, b,
                                                                      offset);
                if (preview.maxX < bounds.minX || preview.minX > bounds.maxX
                    || preview.maxY < bounds.minY || preview.minY > bounds.maxY) {
                    return;
                }
                renderer.drawRect(preview, color);
            });
    } else if (isInDocument(_hover)) {
        if (_model.tool() == PaintTool::Selection) {
            drawToolMode();
            renderer.popClip();
            return;
        }
        const ayt::math::FVector2 a = _viewport.worldToScreen(
            {static_cast<float>(_hover.x) * tw,
             static_cast<float>(_hover.y + 1) * th});
        const ayt::math::FVector2 b = _viewport.worldToScreen(
            {static_cast<float>(_hover.x + 1) * tw,
             static_cast<float>(_hover.y) * th});
        const ayt::math::FRectangle hoverRect = normalizedRect(a, b, offset);
        if (_model.tool() == PaintTool::Stamp) {
            const TileStampDefinition* stamp = doc.tileStamp(
                _model.selectedStampId());
            if (stamp != nullptr) {
                for (const TileStampCell& cell : stamp->cells) {
                    const int64_t col = static_cast<int64_t>(_hover.x)
                        + cell.offsetCol;
                    const int64_t row = static_cast<int64_t>(_hover.y)
                        + cell.offsetRow;
                    if (col < 0 || row < 0 || col >= doc.cols()
                        || row >= doc.rows()) continue;
                    const ayt::math::FVector2 cellA = _viewport.worldToScreen(
                        {static_cast<float>(col) * tw,
                         static_cast<float>(row + 1) * th});
                    const ayt::math::FVector2 cellB = _viewport.worldToScreen(
                        {static_cast<float>(col + 1) * tw,
                         static_cast<float>(row) * th});
                    const ayt::math::FRectangle preview = normalizedRect(
                        cellA, cellB, offset);
                    if (preview.maxX < bounds.minX
                        || preview.minX > bounds.maxX
                        || preview.maxY < bounds.minY
                        || preview.minY > bounds.maxY) continue;
                    uint32_t tileId = cell.tileId;
                    if (cell.terrainId != 0u) {
                        if (const TerrainDefinition* terrain =
                                doc.terrainDefinition(cell.terrainId)) {
                            tileId = terrain->fallbackTileId;
                        }
                    }
                    renderer.drawRect(preview, withAlpha(
                        tilePreviewColor(doc, tileId), 0.24f));
                    if (cell.shadowMask) {
                        if (*cell.shadowMask == ShadowMask_None) {
                            renderer.drawBorderRect(insetRect(preview, 3.0f),
                                {0.92f, 0.27f, 0.30f, 0.85f}, 1.0f);
                        } else {
                            ayt::math::FVector4 shadow = unpackPreviewColor(
                                doc.shadowColor());
                            shadow.w = std::max(shadow.w, 0.48f);
                            drawShadowMask(renderer, preview,
                                *cell.shadowMask, shadow);
                        }
                    }
                    renderer.drawBorderRect(preview,
                        cell.terrainId != 0u
                            ? ayt::math::FVector4{0.57f, 0.86f, 0.53f, 1.0f}
                            : ayt::math::FVector4{0.56f, 0.80f, 1.0f, 1.0f},
                        1.0f);
                }
            }
            drawToolMode();
            renderer.popClip();
            return;
        }
        if (_model.tool() == PaintTool::Shadow
            || _model.tool() == PaintTool::ShadowFill
            || _model.tool() == PaintTool::ShadowRectangle) {
            if (_model.selectedShadowMask() == 0u) {
                renderer.drawRect(
                    hoverRect, {0.92f, 0.27f, 0.30f, 0.20f});
            } else {
                ayt::math::FVector4 color = unpackPreviewColor(
                    doc.shadowColor());
                color.w = std::max(color.w, 0.34f);
                drawShadowMask(renderer, hoverRect,
                    _model.selectedShadowMask(), color);
            }
            renderer.drawBorderRect(
                hoverRect, {0.78f, 0.59f, 1.0f, 1.0f}, 2.0f);
            drawToolMode();
            renderer.popClip();
            return;
        }
        ayt::math::FVector4 previewColor =
            tilePreviewColor(doc, _model.selectedTileId());
        if (_model.tool() == PaintTool::Eraser) {
            previewColor = {0.92f, 0.33f, 0.30f, 1.0f};
        } else if (_model.tool() == PaintTool::Terrain
                   || _model.tool() == PaintTool::TerrainLine
                   || _model.tool() == PaintTool::TerrainRectangle
                   || _model.tool() == PaintTool::TerrainRectangleOutline
                   || _model.tool() == PaintTool::TerrainFill) {
            const TerrainDefinition* terrain = doc.terrainDefinition(
                _model.selectedTerrainId());
            if (terrain != nullptr) {
                previewColor = tilePreviewColor(
                    doc, terrain->fallbackTileId);
            }
        }
        if (_model.tool() != PaintTool::FloodFill
            && _model.tool() != PaintTool::TerrainFill) {
            renderer.drawRect(hoverRect, withAlpha(previewColor, 0.18f));
        }
        renderer.drawBorderRect(
            hoverRect, {0.56f, 0.80f, 1.0f, 1.0f}, 2.0f);
    }
    drawToolMode();
    renderer.popClip();
}

} // namespace ayt::ay2d::editor

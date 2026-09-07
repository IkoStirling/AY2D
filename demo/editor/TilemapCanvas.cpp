#include "TilemapCanvas.h"

#include <AYUI/IRenderBackend.h>

#include <algorithm>
#include <cmath>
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
    markDirty();
}

ayt::math::FVector2 TilemapCanvas::localPoint(
    ayt::math::FVector2 worldPoint) const
{
    const ayt::math::FRectangle bounds = getWorldBounds();
    return {worldPoint.x - bounds.minX, worldPoint.y - bounds.minY};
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
    _lastPointer = event.mousePos;
    updateHover(event.mousePos);
    if (event.mouseButton == 2) {
        _panning = true;
        return true;
    }
    if (event.mouseButton == 1 && isInDocument(_hover)) {
        const uint32_t picked = _model.document().tileAt(
            static_cast<uint32_t>(_hover.x), static_cast<uint32_t>(_hover.y));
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
    if (_model.tool() == PaintTool::FloodFill) {
        _model.applyAt(static_cast<uint32_t>(_hover.x),
                       static_cast<uint32_t>(_hover.y));
        if (_onEdited) {
            _onEdited();
        }
        markDirty();
        return true;
    }
    _model.beginGesture();
    _drawing = true;
    applyCell(_hover);
    return true;
}

bool TilemapCanvas::onMouseMove(const ayt::ui::UIMouseEvent& event)
{
    if (_panning) {
        _viewport.panPixels(event.mousePos.x - _lastPointer.x,
                            event.mousePos.y - _lastPointer.y);
        _lastPointer = event.mousePos;
        updateHover(event.mousePos);
        markDirty();
        return true;
    }
    updateHover(event.mousePos);
    _lastPointer = event.mousePos;
    if (_drawing) {
        applyCell(_hover);
        return true;
    }
    return isInDocument(_hover);
}

bool TilemapCanvas::onMouseButtonUp(const ayt::ui::UIMouseEvent& event)
{
    if (event.mouseButton == 2 && _panning) {
        _panning = false;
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
    return false;
}

bool TilemapCanvas::onMouseWheel(const ayt::ui::UIMouseWheelEvent& event)
{
    const float steps = -event.deltaY / 40.0f;
    _viewport.zoomAt(std::pow(1.1f, steps), localPoint(event.mousePos));
    updateHover(event.mousePos);
    markDirty();
    return true;
}

void TilemapCanvas::onMouseLeave()
{
    if (_drawing || _panning) {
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
    return _panning ? ayt::ui::UiCursorHint::Move
                    : ayt::ui::UiCursorHint::Default;
}

void TilemapCanvas::tick(float dt)
{
    Widget::tick(dt);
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
        }
    }
}

ayt::math::FVector4 TilemapCanvas::tileColor(uint32_t tileId)
{
    if (tileId == 0u) {
        return {0.16f, 0.17f, 0.19f, 1.0f};
    }
    uint32_t hash = tileId * 2654435761u;
    const float r = 0.28f + static_cast<float>(hash & 0xffu) / 255.0f * 0.48f;
    const float g = 0.28f + static_cast<float>((hash >> 8u) & 0xffu) / 255.0f * 0.48f;
    const float b = 0.28f + static_cast<float>((hash >> 16u) & 0xffu) / 255.0f * 0.48f;
    return {r, g, b, 1.0f};
}

void TilemapCanvas::onRender(ayt::ui::IRenderBackend& renderer)
{
    const ayt::math::FRectangle bounds = getWorldBounds();
    renderer.drawRect(bounds, {0.095f, 0.10f, 0.115f, 1.0f});
    renderer.pushClip(bounds);

    const TilemapDocument& doc = _model.document();
    if (doc.cols() == 0u || doc.rows() == 0u) {
        renderer.popClip();
        return;
    }
    const ayt::math::FVector2 offset{bounds.minX, bounds.minY};
    const float tw = static_cast<float>(doc.tileWidth());
    const float th = static_cast<float>(doc.tileHeight());
    const ayt::math::FVector2 mapTopLeft = _viewport.worldToScreen(
        {0.0f, static_cast<float>(doc.rows()) * th});
    const ayt::math::FVector2 mapBottomRight = _viewport.worldToScreen(
        {static_cast<float>(doc.cols()) * tw, 0.0f});
    const ayt::math::FRectangle mapRect = normalizedRect(
        mapTopLeft, mapBottomRight, offset);

    const float cellWidthPx = std::abs(
        _viewport.worldToScreen({tw, 0.0f}).x
        - _viewport.worldToScreen({0.0f, 0.0f}).x);
    const float cellHeightPx = std::abs(
        _viewport.worldToScreen({0.0f, th}).y
        - _viewport.worldToScreen({0.0f, 0.0f}).y);

    if (cellWidthPx < 3.0f || cellHeightPx < 3.0f) {
        renderer.drawRect(mapRect, {0.18f, 0.20f, 0.23f, 1.0f});
        renderer.drawBorderRect(mapRect, {0.35f, 0.58f, 0.88f, 1.0f}, 1.0f);
        renderer.drawText(mapRect, L"Tilemap overview — zoom in to edit", 14,
                          ayt::math::FVector4{0.82f, 0.84f, 0.88f, 1.0f});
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
            const uint32_t tileId = doc.tileAt(static_cast<uint32_t>(col),
                                               static_cast<uint32_t>(row));
            renderer.drawRect(cell, tileColor(tileId));
            if (_showGrid) {
                renderer.drawBorderRect(cell, {0.06f, 0.07f, 0.08f, 0.72f}, 1.0f);
            }
            if (_showCollision && doc.collisionFlagsFor(tileId) != 0u) {
                const float marker = std::min(8.0f, cell.height() * 0.28f);
                renderer.drawRect({cell.minX + 2.0f, cell.minY + 2.0f,
                                   cell.minX + 2.0f + marker,
                                   cell.minY + 2.0f + marker},
                                  {0.95f, 0.25f, 0.22f, 0.95f});
            }
            if (doc.animations().contains(tileId)) {
                const float marker = std::min(8.0f, cell.height() * 0.28f);
                renderer.drawRect({cell.maxX - marker - 2.0f, cell.minY + 2.0f,
                                   cell.maxX - 2.0f, cell.minY + 2.0f + marker},
                                  {1.0f, 0.68f, 0.18f, 0.95f});
            }
            if (cellWidthPx >= 26.0f && cellHeightPx >= 20.0f) {
                renderer.drawText(cell, std::to_wstring(tileId), 12,
                                  ayt::math::FVector4{
                                      0.96f, 0.96f, 0.98f, 0.95f});
            }
        }
    }
    renderer.drawBorderRect(mapRect, {0.42f, 0.66f, 0.96f, 1.0f}, 2.0f);

    if (isInDocument(_hover)) {
        const ayt::math::FVector2 a = _viewport.worldToScreen(
            {static_cast<float>(_hover.x) * tw,
             static_cast<float>(_hover.y + 1) * th});
        const ayt::math::FVector2 b = _viewport.worldToScreen(
            {static_cast<float>(_hover.x + 1) * tw,
             static_cast<float>(_hover.y) * th});
        renderer.drawBorderRect(normalizedRect(a, b, offset),
                                {1.0f, 0.84f, 0.24f, 1.0f}, 2.0f);
    }
    renderer.popClip();
}

} // namespace ayt::ay2d::editor

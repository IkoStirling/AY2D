#include "TileAtlasPicker.h"

#include <AYUI/IRenderBackend.h>

#include <algorithm>
#include <cmath>

namespace ayt::ay2d::editor {
namespace {

constexpr float kPadding = 6.0f;

bool sameTexture(const ayt::ui::ImageTextureHandle& left,
                 const ayt::ui::ImageTextureHandle& right)
{
    return left.handle == right.handle && left.generation == right.generation;
}

bool contains(const ayt::math::FRectangle& rectangle,
              ayt::math::FVector2 point)
{
    return point.x >= rectangle.minX && point.x <= rectangle.maxX
        && point.y >= rectangle.minY && point.y <= rectangle.maxY;
}

} // namespace

void TileAtlasPicker::setAtlas(
    const ayt::ui::ImageTextureHandle& texture,
    const TileAtlasSource& source, std::vector<Cell> cells)
{
    const bool changed = !sameTexture(_texture, texture)
        || !(_source == source) || _cells != cells;
    _texture = texture;
    _source = source;
    _cells = std::move(cells);
    if (changed) {
        frameAtlas();
    } else {
        markDirty();
    }
}

void TileAtlasPicker::clearAtlas()
{
    _texture = {};
    _source = {};
    _cells.clear();
    _selectedTileId = 0u;
    _hoverColumn = _hoverRow = _hoverCellIndex = -1;
    frameAtlas();
}

void TileAtlasPicker::setSelectedTileId(uint32_t tileId)
{
    if (_selectedTileId == tileId) return;
    _selectedTileId = tileId;
    markDirty();
}

void TileAtlasPicker::frameAtlas()
{
    _zoom = 1.0f;
    _pan = {0.0f, 0.0f};
    markDirty();
}

ayt::math::FRectangle TileAtlasPicker::imageRect() const noexcept
{
    const ayt::math::FRectangle bounds = getWorldBounds();
    if (_source.imageWidth == 0u || _source.imageHeight == 0u) {
        return bounds;
    }
    const float availableWidth = std::max(1.0f, bounds.width() - kPadding * 2.0f);
    const float availableHeight = std::max(1.0f, bounds.height() - kPadding * 2.0f);
    const float fit = std::min(
        availableWidth / static_cast<float>(_source.imageWidth),
        availableHeight / static_cast<float>(_source.imageHeight));
    const float scale = fit * _zoom;
    const float width = static_cast<float>(_source.imageWidth) * scale;
    const float height = static_cast<float>(_source.imageHeight) * scale;
    const float centerX = (bounds.minX + bounds.maxX) * 0.5f + _pan.x;
    const float centerY = (bounds.minY + bounds.maxY) * 0.5f + _pan.y;
    return {centerX - width * 0.5f, centerY - height * 0.5f,
            centerX + width * 0.5f, centerY + height * 0.5f};
}

ayt::math::FRectangle TileAtlasPicker::gridCellRect(
    int column, int row) const noexcept
{
    const ayt::math::FRectangle image = imageRect();
    const float scaleX = image.width() / static_cast<float>(_source.imageWidth);
    const float scaleY = image.height() / static_cast<float>(_source.imageHeight);
    const uint32_t x = _source.marginX + static_cast<uint32_t>(column)
        * (_source.tileWidth + _source.spacingX);
    const uint32_t y = _source.marginY + static_cast<uint32_t>(row)
        * (_source.tileHeight + _source.spacingY);
    return {
        image.minX + static_cast<float>(x) * scaleX,
        image.minY + static_cast<float>(y) * scaleY,
        image.minX + static_cast<float>(x + _source.tileWidth) * scaleX,
        image.minY + static_cast<float>(y + _source.tileHeight) * scaleY};
}

ayt::math::FRectangle TileAtlasPicker::sourceCellRect(
    const Cell& cell) const noexcept
{
    const ayt::math::FRectangle image = imageRect();
    const float scaleX = image.width() / static_cast<float>(_source.imageWidth);
    const float scaleY = image.height() / static_cast<float>(_source.imageHeight);
    return {
        image.minX + static_cast<float>(cell.sourceX) * scaleX,
        image.minY + static_cast<float>(cell.sourceY) * scaleY,
        image.minX + static_cast<float>(cell.sourceX + cell.sourceWidth) * scaleX,
        image.minY + static_cast<float>(cell.sourceY + cell.sourceHeight) * scaleY};
}

const TileAtlasPicker::Cell* TileAtlasPicker::importedCell(
    uint32_t sourceX, uint32_t sourceY) const noexcept
{
    const auto found = std::find_if(_cells.begin(), _cells.end(),
        [sourceX, sourceY](const Cell& cell) {
            return cell.sourceX == sourceX && cell.sourceY == sourceY;
        });
    return found == _cells.end() ? nullptr : &*found;
}

TileAtlasPicker::GridCell TileAtlasPicker::hitGrid(
    ayt::math::FVector2 worldPoint) const noexcept
{
    if (!_texture.isValid() || !contains(imageRect(), worldPoint)) {
        return {};
    }
    const ayt::math::FRectangle image = imageRect();
    const float sourceX = (worldPoint.x - image.minX)
        * static_cast<float>(_source.imageWidth) / image.width();
    const float sourceY = (worldPoint.y - image.minY)
        * static_cast<float>(_source.imageHeight) / image.height();
    if (_source.layout == TileAtlasLayout::Regions) {
        for (size_t index = _cells.size(); index > 0u; --index) {
            const Cell& cell = _cells[index - 1u];
            if (sourceX >= cell.sourceX && sourceY >= cell.sourceY
                && sourceX < cell.sourceX + cell.sourceWidth
                && sourceY < cell.sourceY + cell.sourceHeight) {
                return {-1, -1, static_cast<int>(index - 1u), &cell};
            }
        }
        return {};
    }
    if (_source.tileWidth == 0u || _source.tileHeight == 0u
        || _source.columns == 0u || _source.rows == 0u) return {};
    if (sourceX < static_cast<float>(_source.marginX)
        || sourceY < static_cast<float>(_source.marginY)) {
        return {};
    }
    const uint32_t relativeX = static_cast<uint32_t>(
        sourceX - static_cast<float>(_source.marginX));
    const uint32_t relativeY = static_cast<uint32_t>(
        sourceY - static_cast<float>(_source.marginY));
    const uint32_t pitchX = _source.tileWidth + _source.spacingX;
    const uint32_t pitchY = _source.tileHeight + _source.spacingY;
    const uint32_t column = relativeX / pitchX;
    const uint32_t row = relativeY / pitchY;
    if (column >= _source.columns || row >= _source.rows
        || relativeX % pitchX >= _source.tileWidth
        || relativeY % pitchY >= _source.tileHeight) {
        return {};
    }
    const uint32_t cellX = _source.marginX + column * pitchX;
    const uint32_t cellY = _source.marginY + row * pitchY;
    return {static_cast<int>(column), static_cast<int>(row), -1,
            importedCell(cellX, cellY)};
}

void TileAtlasPicker::updateHover(ayt::math::FVector2 worldPoint)
{
    const GridCell hit = hitGrid(worldPoint);
    if (_hoverColumn == hit.column && _hoverRow == hit.row
        && _hoverCellIndex == hit.cellIndex) return;
    _hoverColumn = hit.column;
    _hoverRow = hit.row;
    _hoverCellIndex = hit.cellIndex;
    if (_onStatus && hit.valid()) {
        std::wstring status = hit.column >= 0
            ? L"Atlas cell " + std::to_wstring(hit.column)
                + L", " + std::to_wstring(hit.row)
            : L"Atlas region";
        status += hit.imported != nullptr
            ? L"  ·  Tile " + std::to_wstring(hit.imported->tileId)
            : L"  ·  empty / skipped";
        _onStatus(status);
    }
    markDirty();
}

bool TileAtlasPicker::onMouseMove(const ayt::ui::UIMouseEvent& event)
{
    if (_panning) {
        _pan.x += event.mousePos.x - _lastPointer.x;
        _pan.y += event.mousePos.y - _lastPointer.y;
        _lastPointer = event.mousePos;
        updateHover(event.mousePos);
        markDirty();
        return true;
    }
    _lastPointer = event.mousePos;
    updateHover(event.mousePos);
    return _hoverColumn >= 0 || _hoverCellIndex >= 0;
}

bool TileAtlasPicker::onMouseButtonDown(
    const ayt::ui::UIMouseEvent& event)
{
    _lastPointer = event.mousePos;
    if (event.mouseButton == 2 && _texture.isValid()) {
        _panning = true;
        return true;
    }
    if (event.mouseButton != 0) return false;
    const GridCell hit = hitGrid(event.mousePos);
    if (!hit.valid()) return false;
    if (hit.imported == nullptr) {
        if (_onStatus) {
            _onStatus(L"This atlas cell is transparent and was skipped");
        }
        return true;
    }
    setSelectedTileId(hit.imported->tileId);
    if (_onTileSelected) _onTileSelected(hit.imported->tileId);
    return true;
}

bool TileAtlasPicker::onMouseButtonUp(const ayt::ui::UIMouseEvent& event)
{
    if (event.mouseButton != 2 || !_panning) return false;
    _panning = false;
    markDirty();
    return true;
}

bool TileAtlasPicker::onMouseWheel(
    const ayt::ui::UIMouseWheelEvent& event)
{
    if (!_texture.isValid()) return false;
    const ayt::math::FRectangle bounds = getWorldBounds();
    const ayt::math::FRectangle oldRect = imageRect();
    const float sourceX = (event.mousePos.x - oldRect.minX)
        * static_cast<float>(_source.imageWidth) / oldRect.width();
    const float sourceY = (event.mousePos.y - oldRect.minY)
        * static_cast<float>(_source.imageHeight) / oldRect.height();
    _zoom = std::clamp(
        _zoom * std::pow(1.12f, -event.deltaY / 40.0f), 1.0f, 24.0f);
    const ayt::math::FRectangle newRect = imageRect();
    const float newScaleX = newRect.width()
        / static_cast<float>(_source.imageWidth);
    const float newScaleY = newRect.height()
        / static_cast<float>(_source.imageHeight);
    const float desiredLeft = event.mousePos.x - sourceX * newScaleX;
    const float desiredTop = event.mousePos.y - sourceY * newScaleY;
    _pan.x += desiredLeft - newRect.minX;
    _pan.y += desiredTop - newRect.minY;
    updateHover(event.mousePos);
    markDirty();
    (void)bounds;
    return true;
}

void TileAtlasPicker::onMouseLeave()
{
    if (_panning) return;
    _hoverColumn = _hoverRow = _hoverCellIndex = -1;
    markDirty();
}

ayt::ui::UiCursorHint TileAtlasPicker::getCursorHint() const
{
    return _panning ? ayt::ui::UiCursorHint::Move
                    : ayt::ui::UiCursorHint::Hand;
}

void TileAtlasPicker::tick(float dt)
{
    Widget::tick(dt);
    if (getParent() == nullptr) return;
    const ayt::math::FVector2 parentSize = getParent()->getSize();
    if (getPosition().x != 0.0f || getPosition().y != 0.0f) {
        setPosition({0.0f, 0.0f});
    }
    if (getSize().x != parentSize.x || getSize().y != parentSize.y) {
        setSize(parentSize);
    }
}

void TileAtlasPicker::onRender(ayt::ui::IRenderBackend& renderer)
{
    const ayt::math::FRectangle bounds = getWorldBounds();
    renderer.drawRect(bounds, {0.030f, 0.035f, 0.045f, 1.0f});
    renderer.drawBorderRect(bounds, {0.20f, 0.23f, 0.28f, 1.0f}, 1.0f);
    if (!_texture.isValid() || _source.imageWidth == 0u
        || _source.imageHeight == 0u) {
        ayt::ui::IRenderBackend::TextStyle style;
        style.color = {0.48f, 0.53f, 0.61f, 1.0f};
        style.align = ayt::ui::IRenderBackend::TextStyle::Align::Center;
        style.valign = ayt::ui::IRenderBackend::TextStyle::VAlign::Middle;
        renderer.drawText(bounds, L"Import a tile sheet to browse it", 11, style);
        return;
    }

    renderer.pushClip(bounds);
    const ayt::math::FRectangle image = imageRect();
    renderer.drawRect(image, _texture.handle, {0.0f, 0.0f, 1.0f, 1.0f});

    const float cellWidth = image.width()
        * static_cast<float>(_source.tileWidth)
        / static_cast<float>(_source.imageWidth);
    const float cellHeight = image.height()
        * static_cast<float>(_source.tileHeight)
        / static_cast<float>(_source.imageHeight);
    if (_source.layout == TileAtlasLayout::Grid
        && cellWidth >= 5.0f && cellHeight >= 5.0f) {
        const ayt::math::FVector4 grid{0.28f, 0.72f, 0.96f, 0.48f};
        for (uint32_t row = 0u; row < _source.rows; ++row) {
            for (uint32_t column = 0u; column < _source.columns; ++column) {
                renderer.drawBorderRect(gridCellRect(
                    static_cast<int>(column), static_cast<int>(row)),
                    grid, 1.0f);
            }
        }
    } else if (_source.layout == TileAtlasLayout::Regions) {
        for (const Cell& cell : _cells) {
            renderer.drawBorderRect(sourceCellRect(cell),
                {0.28f, 0.72f, 0.96f, 0.68f}, 1.0f);
        }
    }

    const auto selected = std::find_if(_cells.begin(), _cells.end(),
        [this](const Cell& cell) { return cell.tileId == _selectedTileId; });
    if (selected != _cells.end()) {
        ayt::math::FRectangle selectedRect = sourceCellRect(*selected);
        if (_source.layout == TileAtlasLayout::Grid) {
            const int column = static_cast<int>(
                (selected->sourceX - _source.marginX)
                / (_source.tileWidth + _source.spacingX));
            const int row = static_cast<int>(
                (selected->sourceY - _source.marginY)
                / (_source.tileHeight + _source.spacingY));
            selectedRect = gridCellRect(column, row);
        }
        renderer.drawRect(selectedRect, {0.18f, 0.52f, 0.94f, 0.24f});
        renderer.drawBorderRect(selectedRect,
                                {0.38f, 0.78f, 1.0f, 1.0f}, 2.0f);
    }
    if (_hoverColumn >= 0 && _hoverRow >= 0) {
        const ayt::math::FRectangle hover = gridCellRect(
            _hoverColumn, _hoverRow);
        renderer.drawRect(hover, {1.0f, 1.0f, 1.0f, 0.12f});
        renderer.drawBorderRect(hover, {1.0f, 1.0f, 1.0f, 0.90f}, 1.0f);
    } else if (_hoverCellIndex >= 0
               && _hoverCellIndex < static_cast<int>(_cells.size())) {
        const ayt::math::FRectangle hover = sourceCellRect(
            _cells[static_cast<size_t>(_hoverCellIndex)]);
        renderer.drawRect(hover, {1.0f, 1.0f, 1.0f, 0.12f});
        renderer.drawBorderRect(hover, {1.0f, 1.0f, 1.0f, 0.90f}, 1.0f);
    }
    renderer.popClip();
}

} // namespace ayt::ay2d::editor

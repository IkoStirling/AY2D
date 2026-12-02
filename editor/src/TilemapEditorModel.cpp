#include <AY2DEditor/TilemapEditorModel.h>
#include <AY2DEditor/TiledMapExchange.h>

#include <algorithm>
#include <limits>
#include <utility>

namespace ayt::ay2d::editor {

namespace {

enum class StampTransform { FlipHorizontal, FlipVertical, RotateClockwise };

uint8_t transformShadowMask(uint8_t mask, StampTransform transform) noexcept
{
    uint8_t changed = ShadowMask_None;
    const auto move = [&changed, mask](uint8_t from, uint8_t to) {
        if ((mask & from) != 0u) changed |= to;
    };
    switch (transform) {
    case StampTransform::FlipHorizontal:
        move(ShadowMask_TopLeft, ShadowMask_TopRight);
        move(ShadowMask_TopRight, ShadowMask_TopLeft);
        move(ShadowMask_BottomLeft, ShadowMask_BottomRight);
        move(ShadowMask_BottomRight, ShadowMask_BottomLeft);
        break;
    case StampTransform::FlipVertical:
        move(ShadowMask_TopLeft, ShadowMask_BottomLeft);
        move(ShadowMask_TopRight, ShadowMask_BottomRight);
        move(ShadowMask_BottomLeft, ShadowMask_TopLeft);
        move(ShadowMask_BottomRight, ShadowMask_TopRight);
        break;
    case StampTransform::RotateClockwise:
        move(ShadowMask_TopLeft, ShadowMask_TopRight);
        move(ShadowMask_TopRight, ShadowMask_BottomRight);
        move(ShadowMask_BottomLeft, ShadowMask_TopLeft);
        move(ShadowMask_BottomRight, ShadowMask_BottomLeft);
        break;
    }
    return changed;
}

bool transformStamp(TileStampDefinition& stamp, StampTransform transform)
{
    if (stamp.cells.empty()) return false;
    int64_t minCol = stamp.cells.front().offsetCol;
    int64_t maxCol = minCol;
    int64_t minRow = stamp.cells.front().offsetRow;
    int64_t maxRow = minRow;
    for (const TileStampCell& cell : stamp.cells) {
        minCol = (std::min)(minCol, static_cast<int64_t>(cell.offsetCol));
        maxCol = (std::max)(maxCol, static_cast<int64_t>(cell.offsetCol));
        minRow = (std::min)(minRow, static_cast<int64_t>(cell.offsetRow));
        maxRow = (std::max)(maxRow, static_cast<int64_t>(cell.offsetRow));
    }
    for (TileStampCell& cell : stamp.cells) {
        int64_t col = cell.offsetCol;
        int64_t row = cell.offsetRow;
        switch (transform) {
        case StampTransform::FlipHorizontal:
            col = minCol + maxCol - cell.offsetCol;
            break;
        case StampTransform::FlipVertical:
            row = minRow + maxRow - cell.offsetRow;
            break;
        case StampTransform::RotateClockwise:
            col = minCol + cell.offsetRow - minRow;
            row = minRow + maxCol - cell.offsetCol;
            break;
        }
        if (col < -TilemapDocument::kMaxStampOffset
            || col > TilemapDocument::kMaxStampOffset
            || row < -TilemapDocument::kMaxStampOffset
            || row > TilemapDocument::kMaxStampOffset) return false;
        cell.offsetCol = static_cast<int32_t>(col);
        cell.offsetRow = static_cast<int32_t>(row);
        if (cell.shadowMask) {
            *cell.shadowMask = transformShadowMask(*cell.shadowMask, transform);
        }
    }
    return true;
}

} // namespace

TilemapEditorModel::TilemapEditorModel()
{
    newDocument(32u, 18u, 32u, 32u, 0u);
}

bool TilemapEditorModel::newDocument(uint32_t cols, uint32_t rows,
                                     uint32_t tileWidth,
                                     uint32_t tileHeight,
                                     uint32_t defaultTileId)
{
    if (!_document.create(cols, rows, tileWidth, tileHeight, defaultTileId)) {
        return false;
    }
    _selectedTerrainId = 0u;
    _selectedStampId = 0u;
    _selectedShadowMask = ShadowMask_All;
    _selection = {};
    _clipboard = {};
    resetHistory(false);
    return true;
}

bool TilemapEditorModel::open(const std::string& path, std::string* error)
{
    TilemapDocument loaded;
    if (!loaded.load(path, error)) {
        return false;
    }
    _document = std::move(loaded);
    _selectedTerrainId = _document.terrains().empty()
        ? 0u : _document.terrains().begin()->first;
    _selectedStampId = 0u;
    _selectedShadowMask = ShadowMask_All;
    _selection = {};
    _clipboard = {};
    resetHistory(true);
    return true;
}

bool TilemapEditorModel::save(const std::string& path, std::string* error)
{
    if (_gestureActive) {
        endGesture();
    }
    if (!_document.save(path, error)) {
        return false;
    }
    _savedCursor = _cursor;
    syncDirtyFlag();
    return true;
}

bool TilemapEditorModel::importTiledMap(
    const std::string& path, std::vector<std::string>* warnings,
    std::string* error)
{
    TilemapDocument imported;
    TiledMapExchangeReport report;
    if (!importTiledMapDocument(path, imported, &report, error)) {
        return false;
    }
    _document = std::move(imported);
    _selectedTileId = _document.tileAssets().empty()
        ? 0u : _document.tileAssets().begin()->first;
    _selectedTerrainId = 0u;
    _selectedStampId = 0u;
    _selectedShadowMask = ShadowMask_All;
    _selection = {};
    _clipboard = {};
    resetHistory(false);
    if (warnings != nullptr) *warnings = std::move(report.warnings);
    return true;
}

bool TilemapEditorModel::importTiledTileset(
    const std::string& path, std::vector<std::string>* warnings,
    std::string* error)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    TiledMapExchangeReport report;
    if (!importTiledTilesetAssets(path, _document, &report, error)) {
        return false;
    }
    if (warnings != nullptr) *warnings = std::move(report.warnings);
    return commitSnapshot(before);
}

bool TilemapEditorModel::exportTiledMap(
    const std::string& path, std::vector<std::string>* warnings,
    std::string* error) const
{
    TiledMapExchangeReport report;
    const bool exported = exportTiledMapDocument(
        _document, path, &report, error);
    if (warnings != nullptr) *warnings = std::move(report.warnings);
    return exported;
}

bool TilemapEditorModel::setSelection(uint32_t firstCol, uint32_t firstRow,
                                      uint32_t lastCol,
                                      uint32_t lastRow) noexcept
{
    if (_document.cols() == 0u || _document.rows() == 0u) {
        _selection = {};
        return false;
    }
    const uint32_t minCol = std::min(firstCol, lastCol);
    const uint32_t minRow = std::min(firstRow, lastRow);
    const uint32_t maxCol = std::max(firstCol, lastCol);
    const uint32_t maxRow = std::max(firstRow, lastRow);
    if (minCol >= _document.cols() || minRow >= _document.rows()) {
        _selection = {};
        return false;
    }
    _selection = {
        minCol,
        minRow,
        std::min(maxCol, _document.cols() - 1u),
        std::min(maxRow, _document.rows() - 1u),
        true};
    return true;
}

TileRegionClipboard TilemapEditorModel::captureSelection() const
{
    TileRegionClipboard result;
    if (!_selection.valid) return result;
    result.cols = _selection.width();
    result.rows = _selection.height();
    const size_t cellCount = static_cast<size_t>(result.cols) * result.rows;
    result.tiles.reserve(cellCount);
    result.terrainIds.reserve(cellCount);
    result.shadowMasks.reserve(cellCount);
    for (uint32_t row = _selection.firstRow;
         row <= _selection.lastRow; ++row) {
        for (uint32_t col = _selection.firstCol;
             col <= _selection.lastCol; ++col) {
            result.tiles.push_back(_document.tileAt(col, row));
            result.terrainIds.push_back(_document.terrainAt(col, row));
            result.shadowMasks.push_back(_document.shadowMaskAt(col, row));
        }
    }
    return result;
}

bool TilemapEditorModel::copySelection()
{
    TileRegionClipboard copy = captureSelection();
    if (!copy.valid()) return false;
    _clipboard = std::move(copy);
    return true;
}

void TilemapEditorModel::clearSelectionCells()
{
    if (!_selection.valid) return;
    for (uint32_t row = _selection.firstRow;
         row <= _selection.lastRow; ++row) {
        for (uint32_t col = _selection.firstCol;
             col <= _selection.lastCol; ++col) {
            (void)_document.paint(col, row, _document.defaultTileId());
            (void)_document.paintShadow(col, row, ShadowMask_None);
        }
    }
}

bool TilemapEditorModel::deleteSelection()
{
    if (!_selection.valid) return false;
    const TilemapDocument::Snapshot before = _document.snapshot();
    clearSelectionCells();
    return commitSnapshot(before);
}

bool TilemapEditorModel::cutSelection()
{
    if (!copySelection()) return false;
    return deleteSelection();
}

bool TilemapEditorModel::writeRegion(const TileRegionClipboard& region,
                                     uint32_t firstCol, uint32_t firstRow,
                                     bool clearSelectionFirst)
{
    if (!region.valid() || firstCol >= _document.cols()
        || firstRow >= _document.rows()
        || region.cols > _document.cols() - firstCol
        || region.rows > _document.rows() - firstRow) {
        return false;
    }
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (clearSelectionFirst) clearSelectionCells();
    for (uint32_t row = 0u; row < region.rows; ++row) {
        for (uint32_t col = 0u; col < region.cols; ++col) {
            const size_t index = static_cast<size_t>(row) * region.cols + col;
            const uint32_t targetCol = firstCol + col;
            const uint32_t targetRow = firstRow + row;
            if (region.terrainIds[index] != 0u
                && _document.terrainDefinition(
                    region.terrainIds[index]) != nullptr) {
                (void)_document.paintTerrain(
                    targetCol, targetRow, region.terrainIds[index]);
            } else {
                (void)_document.paint(
                    targetCol, targetRow, region.tiles[index]);
            }
            (void)_document.paintShadow(
                targetCol, targetRow, region.shadowMasks[index]);
        }
    }
    (void)setSelection(firstCol, firstRow,
        firstCol + region.cols - 1u, firstRow + region.rows - 1u);
    return commitSnapshot(before);
}

bool TilemapEditorModel::pasteSelection(uint32_t firstCol,
                                        uint32_t firstRow)
{
    return writeRegion(_clipboard, firstCol, firstRow, false);
}

bool TilemapEditorModel::pasteSelection()
{
    if (!_clipboard.valid()) return false;
    const uint32_t anchorCol = _selection.valid
        ? _selection.firstCol : 0u;
    const uint32_t anchorRow = _selection.valid
        ? _selection.firstRow : 0u;
    return pasteSelection(anchorCol, anchorRow);
}

bool TilemapEditorModel::moveSelection(int32_t deltaCols,
                                       int32_t deltaRows)
{
    if (!_selection.valid || (deltaCols == 0 && deltaRows == 0)) {
        return false;
    }
    const int64_t firstCol = static_cast<int64_t>(_selection.firstCol)
        + deltaCols;
    const int64_t firstRow = static_cast<int64_t>(_selection.firstRow)
        + deltaRows;
    if (firstCol < 0 || firstRow < 0
        || firstCol + _selection.width() > _document.cols()
        || firstRow + _selection.height() > _document.rows()) {
        return false;
    }
    const TileRegionClipboard moving = captureSelection();
    return writeRegion(moving, static_cast<uint32_t>(firstCol),
        static_cast<uint32_t>(firstRow), true);
}

bool TilemapEditorModel::flipSelectionHorizontal()
{
    TileRegionClipboard source = captureSelection();
    if (!source.valid()) return false;
    TileRegionClipboard flipped = source;
    for (uint32_t row = 0u; row < source.rows; ++row) {
        for (uint32_t col = 0u; col < source.cols; ++col) {
            const size_t from = static_cast<size_t>(row) * source.cols + col;
            const size_t to = static_cast<size_t>(row) * source.cols
                + (source.cols - 1u - col);
            flipped.tiles[to] = source.tiles[from];
            flipped.terrainIds[to] = source.terrainIds[from];
            flipped.shadowMasks[to] = transformShadowMask(
                source.shadowMasks[from], StampTransform::FlipHorizontal);
        }
    }
    return writeRegion(flipped, _selection.firstCol, _selection.firstRow,
                       true);
}

bool TilemapEditorModel::flipSelectionVertical()
{
    TileRegionClipboard source = captureSelection();
    if (!source.valid()) return false;
    TileRegionClipboard flipped = source;
    for (uint32_t row = 0u; row < source.rows; ++row) {
        for (uint32_t col = 0u; col < source.cols; ++col) {
            const size_t from = static_cast<size_t>(row) * source.cols + col;
            const size_t to = static_cast<size_t>(source.rows - 1u - row)
                * source.cols + col;
            flipped.tiles[to] = source.tiles[from];
            flipped.terrainIds[to] = source.terrainIds[from];
            flipped.shadowMasks[to] = transformShadowMask(
                source.shadowMasks[from], StampTransform::FlipVertical);
        }
    }
    return writeRegion(flipped, _selection.firstCol, _selection.firstRow,
                       true);
}

bool TilemapEditorModel::rotateSelectionClockwise()
{
    const TileRegionClipboard source = captureSelection();
    if (!source.valid()) return false;
    TileRegionClipboard rotated;
    rotated.cols = source.rows;
    rotated.rows = source.cols;
    const size_t cellCount = source.tiles.size();
    rotated.tiles.resize(cellCount);
    rotated.terrainIds.resize(cellCount);
    rotated.shadowMasks.resize(cellCount);
    if (rotated.cols > _document.cols() - _selection.firstCol
        || rotated.rows > _document.rows() - _selection.firstRow) {
        return false;
    }
    for (uint32_t row = 0u; row < source.rows; ++row) {
        for (uint32_t col = 0u; col < source.cols; ++col) {
            // Rows increase with world Y, so screen-clockwise sends +X toward -Y.
            const uint32_t targetCol = row;
            const uint32_t targetRow = source.cols - 1u - col;
            const size_t from = static_cast<size_t>(row) * source.cols + col;
            const size_t to = static_cast<size_t>(targetRow) * rotated.cols
                + targetCol;
            rotated.tiles[to] = source.tiles[from];
            rotated.terrainIds[to] = source.terrainIds[from];
            rotated.shadowMasks[to] = transformShadowMask(
                source.shadowMasks[from], StampTransform::RotateClockwise);
        }
    }
    return writeRegion(rotated, _selection.firstCol, _selection.firstRow,
                       true);
}

bool TilemapEditorModel::saveSelectionAsStamp(uint32_t stampId,
                                               std::string name,
                                               bool skipDefaultTiles)
{
    const TileRegionClipboard source = captureSelection();
    if (!source.valid() || stampId == 0u || name.empty()) return false;
    TileStampDefinition stamp;
    stamp.stampId = stampId;
    stamp.name = std::move(name);
    for (uint32_t row = 0u; row < source.rows; ++row) {
        for (uint32_t col = 0u; col < source.cols; ++col) {
            const uint32_t tileId = source.tiles[
                static_cast<size_t>(row) * source.cols + col];
            const uint32_t terrainId = source.terrainIds[
                static_cast<size_t>(row) * source.cols + col];
            const uint8_t shadowMask = source.shadowMasks[
                static_cast<size_t>(row) * source.cols + col];
            if (skipDefaultTiles && tileId == _document.defaultTileId()
                && terrainId == 0u && shadowMask == ShadowMask_None) {
                continue;
            }
            stamp.cells.push_back({static_cast<int32_t>(col),
                                   static_cast<int32_t>(row), tileId,
                                   terrainId, shadowMask});
        }
    }
    if (stamp.cells.empty()) return false;
    return setTileStamp(std::move(stamp));
}

bool TilemapEditorModel::flipSelectedStampHorizontal()
{
    const TileStampDefinition* selected = _document.tileStamp(_selectedStampId);
    if (selected == nullptr) return false;
    TileStampDefinition changed = *selected;
    return transformStamp(changed, StampTransform::FlipHorizontal)
        && setTileStamp(std::move(changed));
}

bool TilemapEditorModel::flipSelectedStampVertical()
{
    const TileStampDefinition* selected = _document.tileStamp(_selectedStampId);
    if (selected == nullptr) return false;
    TileStampDefinition changed = *selected;
    return transformStamp(changed, StampTransform::FlipVertical)
        && setTileStamp(std::move(changed));
}

bool TilemapEditorModel::rotateSelectedStampClockwise()
{
    const TileStampDefinition* selected = _document.tileStamp(_selectedStampId);
    if (selected == nullptr) return false;
    TileStampDefinition changed = *selected;
    return transformStamp(changed, StampTransform::RotateClockwise)
        && setTileStamp(std::move(changed));
}

void TilemapEditorModel::resetHistory(bool saved)
{
    _history.clear();
    _history.push_back(_document.snapshot());
    _cursor = 0u;
    _savedCursor = saved ? 0u : kUnsaved;
    _gestureActive = false;
    syncDirtyFlag();
}

size_t TilemapEditorModel::snapshotByteSize(
    const TilemapDocument::Snapshot& snapshot) noexcept
{
    size_t bytes = sizeof(snapshot);
    const auto add = [&bytes](size_t count, size_t elementSize) {
        if (count > ((std::numeric_limits<size_t>::max)() - bytes)
                        / elementSize) {
            bytes = (std::numeric_limits<size_t>::max)();
        } else {
            bytes += count * elementSize;
        }
    };
    for (const TilemapLayer& layer : snapshot.layers) {
        add(layer.tiles.size(), sizeof(uint32_t));
        add(layer.terrainIds.size(), sizeof(uint32_t));
        add(layer.name.size(), sizeof(char));
    }
    add(snapshot.shadowMasks.size(), sizeof(uint8_t));
    for (const std::string& folder : snapshot.assetFolders) {
        add(folder.size(), sizeof(char));
    }
    add(snapshot.tileAssets.size(), sizeof(TileAssetEntry));
    for (const auto& [tileId, asset] : snapshot.tileAssets) {
        (void)tileId;
        add(asset.name.size() + asset.folder.size(), sizeof(char));
    }
    add(snapshot.tileAtlases.size(), sizeof(TileAtlasSource));
    for (const auto& [atlasId, atlas] : snapshot.tileAtlases) {
        (void)atlasId;
        add(atlas.name.size() + atlas.sourcePath.size(), sizeof(char));
    }
    add(snapshot.tileStamps.size(), sizeof(TileStampDefinition));
    for (const auto& [stampId, stamp] : snapshot.tileStamps) {
        (void)stampId;
        add(stamp.name.size(), sizeof(char));
        add(stamp.cells.size(), sizeof(TileStampCell));
    }
    for (const auto& [terrainId, terrain] : snapshot.terrains) {
        (void)terrainId;
        add(sizeof(TerrainDefinition) + terrain.name.size(), sizeof(char));
        add(terrain.rules.size(), sizeof(AutoTileRule));
    }
    add(snapshot.collisionFlags.size(), sizeof(std::pair<uint32_t, uint32_t>));
    for (const auto& [tileId, frames] : snapshot.animations) {
        (void)tileId;
        add(frames.size(), sizeof(TileAnimationFrame));
    }
    return bytes;
}

void TilemapEditorModel::pruneHistory()
{
    size_t totalBytes = 0u;
    for (const TilemapDocument::Snapshot& snapshot : _history) {
        const size_t snapshotBytes = snapshotByteSize(snapshot);
        if (snapshotBytes > (std::numeric_limits<size_t>::max)() - totalBytes) {
            totalBytes = (std::numeric_limits<size_t>::max)();
            break;
        }
        totalBytes += snapshotBytes;
    }
    while (_history.size() > 1u
           && (_history.size() > kMaxHistoryEntries
               || totalBytes > kMaxHistoryBytes)) {
        totalBytes -= std::min(totalBytes, snapshotByteSize(_history.front()));
        _history.erase(_history.begin());
        if (_cursor > 0u) --_cursor;
        if (_savedCursor == 0u) {
            _savedCursor = kUnsaved;
        } else if (_savedCursor != kUnsaved) {
            --_savedCursor;
        }
    }
}

void TilemapEditorModel::beginGesture()
{
    if (_gestureActive) {
        return;
    }
    _gestureBefore = _document.snapshot();
    _gestureActive = true;
}

bool TilemapEditorModel::applyAt(uint32_t col, uint32_t row)
{
    const bool implicitGesture = !_gestureActive;
    if (implicitGesture) {
        beginGesture();
    }
    bool accepted = false;
    switch (_tool) {
    case PaintTool::Selection:
        accepted = false;
        break;
    case PaintTool::Pencil:
        accepted = _document.paint(col, row, _selectedTileId);
        break;
    case PaintTool::Eraser:
        accepted = _document.paint(col, row, _document.defaultTileId());
        break;
    case PaintTool::FloodFill:
        accepted = _document.floodFill(col, row, _selectedTileId) > 0u;
        break;
    case PaintTool::Rectangle:
    case PaintTool::RectangleOutline:
        accepted = _document.paint(col, row, _selectedTileId);
        break;
    case PaintTool::Line:
        accepted = _document.paint(col, row, _selectedTileId);
        break;
    case PaintTool::Terrain:
        accepted = _document.paintTerrain(col, row, _selectedTerrainId);
        break;
    case PaintTool::TerrainFill:
        accepted = _document.floodFillTerrain(
            col, row, _selectedTerrainId) > 0u;
        break;
    case PaintTool::TerrainLine:
        accepted = _document.paintTerrain(col, row, _selectedTerrainId);
        break;
    case PaintTool::TerrainRectangle:
    case PaintTool::TerrainRectangleOutline:
        accepted = _document.paintTerrain(col, row, _selectedTerrainId);
        break;
    case PaintTool::Stamp:
        accepted = _document.paintStamp(col, row, _selectedStampId) > 0u;
        break;
    case PaintTool::Shadow:
        accepted = _document.paintShadow(col, row, _selectedShadowMask);
        break;
    case PaintTool::ShadowFill:
        accepted = _document.floodFillShadow(
            col, row, _selectedShadowMask) > 0u;
        break;
    case PaintTool::ShadowRectangle:
        accepted = _document.paintShadow(col, row, _selectedShadowMask);
        break;
    }
    if (implicitGesture) {
        endGesture();
    }
    return accepted;
}

bool TilemapEditorModel::applyRectangle(uint32_t firstCol,
                                        uint32_t firstRow,
                                        uint32_t lastCol,
                                        uint32_t lastRow)
{
    const bool implicitGesture = !_gestureActive;
    if (implicitGesture) {
        beginGesture();
    }
    const bool changed = _document.paintRect(
        firstCol, firstRow, lastCol, lastRow, _selectedTileId) > 0u;
    if (implicitGesture) {
        endGesture();
    }
    return changed;
}

bool TilemapEditorModel::applyRectangleOutline(uint32_t firstCol,
                                               uint32_t firstRow,
                                               uint32_t lastCol,
                                               uint32_t lastRow)
{
    const bool implicitGesture = !_gestureActive;
    if (implicitGesture) beginGesture();
    const bool changed = _document.paintRectOutline(
        firstCol, firstRow, lastCol, lastRow, _selectedTileId) > 0u;
    if (implicitGesture) endGesture();
    return changed;
}

bool TilemapEditorModel::applyLine(uint32_t firstCol,
                                   uint32_t firstRow,
                                   uint32_t lastCol,
                                   uint32_t lastRow)
{
    const bool implicitGesture = !_gestureActive;
    if (implicitGesture) beginGesture();
    const bool changed = _document.paintLine(
        firstCol, firstRow, lastCol, lastRow, _selectedTileId) > 0u;
    if (implicitGesture) endGesture();
    return changed;
}

bool TilemapEditorModel::applyTerrainLine(uint32_t firstCol,
                                          uint32_t firstRow,
                                          uint32_t lastCol,
                                          uint32_t lastRow)
{
    const bool implicitGesture = !_gestureActive;
    if (implicitGesture) beginGesture();
    const bool changed = _document.paintTerrainLine(
        firstCol, firstRow, lastCol, lastRow, _selectedTerrainId) > 0u;
    if (implicitGesture) endGesture();
    return changed;
}

bool TilemapEditorModel::applyTerrainRectangle(uint32_t firstCol,
                                               uint32_t firstRow,
                                               uint32_t lastCol,
                                               uint32_t lastRow)
{
    const bool implicitGesture = !_gestureActive;
    if (implicitGesture) beginGesture();
    const bool changed = _document.paintTerrainRect(
        firstCol, firstRow, lastCol, lastRow, _selectedTerrainId) > 0u;
    if (implicitGesture) endGesture();
    return changed;
}

bool TilemapEditorModel::applyTerrainRectangleOutline(
    uint32_t firstCol, uint32_t firstRow,
    uint32_t lastCol, uint32_t lastRow)
{
    const bool implicitGesture = !_gestureActive;
    if (implicitGesture) beginGesture();
    const bool changed = _document.paintTerrainRectOutline(
        firstCol, firstRow, lastCol, lastRow, _selectedTerrainId) > 0u;
    if (implicitGesture) endGesture();
    return changed;
}

bool TilemapEditorModel::applyShadowRectangle(
    uint32_t firstCol, uint32_t firstRow,
    uint32_t lastCol, uint32_t lastRow)
{
    const bool implicitGesture = !_gestureActive;
    if (implicitGesture) beginGesture();
    const bool changed = _document.paintShadowRect(
        firstCol, firstRow, lastCol, lastRow, _selectedShadowMask) > 0u;
    if (implicitGesture) endGesture();
    return changed;
}

bool TilemapEditorModel::endGesture()
{
    if (!_gestureActive) {
        return false;
    }
    _gestureActive = false;
    return commitSnapshot(_gestureBefore);
}

void TilemapEditorModel::cancelGesture()
{
    if (!_gestureActive) {
        return;
    }
    _document.restore(_gestureBefore);
    _gestureActive = false;
    syncDirtyFlag();
}

bool TilemapEditorModel::commitSnapshot(
    const TilemapDocument::Snapshot& before)
{
    if (_document.snapshot() == before) {
        syncDirtyFlag();
        return false;
    }
    if (_cursor + 1u < _history.size()) {
        _history.erase(_history.begin() + static_cast<std::ptrdiff_t>(_cursor + 1u),
                       _history.end());
        if (_savedCursor > _cursor) {
            _savedCursor = kUnsaved;
        }
    }
    _history.push_back(_document.snapshot());
    ++_cursor;
    pruneHistory();
    syncDirtyFlag();
    return true;
}

bool TilemapEditorModel::setActiveLayer(size_t index) noexcept
{
    if (_gestureActive) {
        return index == _document.activeLayerIndex();
    }
    if (!_document.setActiveLayer(index)) return false;
    if (_cursor < _history.size()) {
        _history[_cursor] = _document.snapshot();
    }
    return true;
}

bool TilemapEditorModel::resizeMap(uint32_t cols, uint32_t rows,
                                   uint32_t tileWidth, uint32_t tileHeight,
                                   uint32_t defaultTileId)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.resize(cols, rows, tileWidth, tileHeight, defaultTileId)) {
        return false;
    }
    validateSelection();
    commitSnapshot(before);
    return true;
}

bool TilemapEditorModel::shiftMap(int32_t deltaCols, int32_t deltaRows)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.shift(deltaCols, deltaRows)) return false;
    clearSelection();
    return commitSnapshot(before);
}

bool TilemapEditorModel::setCollisionFlags(uint32_t tileId, uint32_t flags)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.setCollisionFlags(tileId, flags)) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::setAnimation(
    uint32_t tileId, std::vector<TileAnimationFrame> frames)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.setAnimation(tileId, std::move(frames))) {
        return false;
    }
    return commitSnapshot(before);
}

uint32_t TilemapEditorModel::animationPreviewTileId(
    uint32_t sourceTileId, uint64_t elapsedMs) const noexcept
{
    const auto found = _document.animations().find(sourceTileId);
    if (found == _document.animations().end() || found->second.empty()) {
        return sourceTileId;
    }
    uint64_t duration = 0u;
    for (const TileAnimationFrame& frame : found->second) {
        duration += frame.durationMs;
    }
    if (duration == 0u) return sourceTileId;
    uint64_t cursor = elapsedMs % duration;
    for (const TileAnimationFrame& frame : found->second) {
        if (frame.durationMs != 0u && cursor < frame.durationMs) {
            return frame.tileId;
        }
        cursor -= std::min<uint64_t>(cursor, frame.durationMs);
    }
    return sourceTileId;
}

bool TilemapEditorModel::addLayer(std::string name)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.addLayer(std::move(name))) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::duplicateLayer(size_t index)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.duplicateLayer(index)) return false;
    return commitSnapshot(before);
}

bool TilemapEditorModel::removeLayer(size_t index)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.removeLayer(index)) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::moveLayer(size_t index, int direction)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.moveLayer(index, direction)) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::renameLayer(size_t index, std::string name)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.renameLayer(index, std::move(name))) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::setLayerVisible(size_t index, bool visible)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.setLayerVisible(index, visible)) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::replaceManualTiles(
    uint32_t fromTileId, uint32_t toTileId)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (_document.replaceManualTiles(fromTileId, toTileId) == 0u) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::replaceManualTilesInSelection(
    uint32_t fromTileId, uint32_t toTileId)
{
    if (!_selection.valid) return false;
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (_document.replaceManualTilesInRect(
            _selection.firstCol, _selection.firstRow,
            _selection.lastCol, _selection.lastRow,
            fromTileId, toTileId) == 0u) return false;
    return commitSnapshot(before);
}

bool TilemapEditorModel::addAssetFolder(std::string path)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.addAssetFolder(std::move(path))) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::ensureTileAsset(uint32_t tileId, std::string name,
                                         std::string folder)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.ensureTileAsset(
            tileId, std::move(name), std::move(folder))) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::moveTileAsset(uint32_t tileId, std::string folder)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.moveTileAsset(tileId, std::move(folder))) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::renameTileAsset(uint32_t tileId, std::string name)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.renameTileAsset(tileId, std::move(name))) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::setTileAssetPreviewColor(uint32_t tileId,
                                                  uint32_t rgba)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.setTileAssetPreviewColor(tileId, rgba)) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::setTileAssetTint(uint32_t tileId, uint32_t rgba)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.setTileAssetTint(tileId, rgba)) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::importTileAtlas(
    TileAtlasSource source, std::string folder,
    std::vector<AtlasTileImport> tiles)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.importTileAtlas(
            std::move(source), std::move(folder), std::move(tiles))) {
        return false;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::relinkTileAtlasSources(
    const std::map<uint32_t, std::string>& sourcePaths)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.relinkTileAtlasSources(sourcePaths)) return false;
    return commitSnapshot(before);
}

bool TilemapEditorModel::setTileStamp(TileStampDefinition definition)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    const uint32_t stampId = definition.stampId;
    if (!_document.setTileStamp(std::move(definition))) return false;
    _selectedStampId = stampId;
    return commitSnapshot(before);
}

bool TilemapEditorModel::removeTileStamp(uint32_t stampId)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.removeTileStamp(stampId)) return false;
    if (_selectedStampId == stampId) _selectedStampId = 0u;
    return commitSnapshot(before);
}

bool TilemapEditorModel::duplicateSelectedStamp()
{
    const TileStampDefinition* selected = _document.tileStamp(_selectedStampId);
    if (selected == nullptr) return false;
    uint32_t nextId = 1u;
    for (const auto& [stampId, definition] : _document.tileStamps()) {
        (void)definition;
        if (stampId != nextId) break;
        ++nextId;
    }
    TileStampDefinition copy = *selected;
    copy.stampId = nextId;
    copy.name += " Copy";
    return setTileStamp(std::move(copy));
}

bool TilemapEditorModel::renameSelectedStamp(std::string name)
{
    const TileStampDefinition* selected = _document.tileStamp(_selectedStampId);
    if (selected == nullptr || name.empty() || selected->name == name)
        return false;
    TileStampDefinition changed = *selected;
    changed.name = std::move(name);
    return setTileStamp(std::move(changed));
}

bool TilemapEditorModel::setSelectedShadowMask(uint8_t mask) noexcept
{
    if ((mask & ~ShadowMask_All) != 0u) return false;
    _selectedShadowMask = mask;
    return true;
}

bool TilemapEditorModel::setShadowColor(uint32_t rgba)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.setShadowColor(rgba)) return false;
    return commitSnapshot(before);
}

bool TilemapEditorModel::setSelectedStampId(uint32_t stampId) noexcept
{
    if (_document.tileStamp(stampId) == nullptr) return false;
    _selectedStampId = stampId;
    return true;
}

bool TilemapEditorModel::setTerrainDefinition(TerrainDefinition definition)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    const uint32_t terrainId = definition.terrainId;
    if (!_document.setTerrainDefinition(std::move(definition))) {
        return false;
    }
    _selectedTerrainId = terrainId;
    return commitSnapshot(before);
}

bool TilemapEditorModel::removeTerrainDefinition(uint32_t terrainId)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.removeTerrainDefinition(terrainId)) {
        return false;
    }
    if (_selectedTerrainId == terrainId) {
        _selectedTerrainId = _document.terrains().empty()
            ? 0u : _document.terrains().begin()->first;
    }
    return commitSnapshot(before);
}

bool TilemapEditorModel::undo()
{
    if (_gestureActive) {
        endGesture();
    }
    if (!canUndo()) {
        return false;
    }
    --_cursor;
    restoreHistorySnapshot();
    return true;
}

bool TilemapEditorModel::redo()
{
    if (_gestureActive) {
        endGesture();
    }
    if (!canRedo()) {
        return false;
    }
    ++_cursor;
    restoreHistorySnapshot();
    return true;
}

void TilemapEditorModel::restoreHistorySnapshot()
{
    _document.restore(_history[_cursor]);
    validateSelection();
    const auto& terrains = _document.terrains();
    if (_selectedTerrainId != 0u && !terrains.contains(_selectedTerrainId)) {
        _selectedTerrainId = terrains.empty() ? 0u : terrains.begin()->first;
    }
    if (_selectedStampId != 0u
        && _document.tileStamp(_selectedStampId) == nullptr) {
        _selectedStampId = 0u;
        if (_tool == PaintTool::Stamp) _tool = PaintTool::Pencil;
    }
    syncDirtyFlag();
}

void TilemapEditorModel::syncDirtyFlag()
{
    _document.setDirty(dirty());
}

void TilemapEditorModel::validateSelection() noexcept
{
    if (!_selection.valid || _selection.firstCol >= _document.cols()
        || _selection.firstRow >= _document.rows()) {
        _selection = {};
        return;
    }
    _selection.lastCol = std::min(
        _selection.lastCol, _document.cols() - 1u);
    _selection.lastRow = std::min(
        _selection.lastRow, _document.rows() - 1u);
}

} // namespace ayt::ay2d::editor

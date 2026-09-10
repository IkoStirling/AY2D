#include <AY2DEditor/TilemapEditorModel.h>

#include <algorithm>
#include <limits>
#include <utility>

namespace ayt::ay2d::editor {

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
    resetHistory(true);
    return true;
}

bool TilemapEditorModel::save(const std::string& path, std::string* error)
{
    if (!_document.save(path, error)) {
        return false;
    }
    _savedCursor = _cursor;
    syncDirtyFlag();
    return true;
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
        accepted = _document.paint(col, row, _selectedTileId);
        break;
    case PaintTool::Terrain:
        accepted = _document.paintTerrain(col, row, _selectedTerrainId);
        break;
    case PaintTool::Stamp:
        if (const TileStampDefinition* stamp =
                _document.tileStamp(_selectedStampId)) {
            for (const TileStampCell& cell : stamp->cells) {
                const int64_t targetCol = static_cast<int64_t>(col)
                    + cell.offsetCol;
                const int64_t targetRow = static_cast<int64_t>(row)
                    + cell.offsetRow;
                if (targetCol < 0 || targetRow < 0
                    || targetCol >= _document.cols()
                    || targetRow >= _document.rows()) continue;
                accepted = _document.paint(
                    static_cast<uint32_t>(targetCol),
                    static_cast<uint32_t>(targetRow), cell.tileId)
                    || accepted;
            }
        }
        break;
    case PaintTool::Shadow:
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
    commitSnapshot(before);
    return true;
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

bool TilemapEditorModel::addLayer(std::string name)
{
    const TilemapDocument::Snapshot before = _document.snapshot();
    if (!_document.addLayer(std::move(name))) {
        return false;
    }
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
    _document.restore(_history[_cursor]);
    if (_selectedStampId != 0u
        && _document.tileStamp(_selectedStampId) == nullptr) {
        _selectedStampId = 0u;
        if (_tool == PaintTool::Stamp) _tool = PaintTool::Pencil;
    }
    syncDirtyFlag();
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
    _document.restore(_history[_cursor]);
    if (_selectedStampId != 0u
        && _document.tileStamp(_selectedStampId) == nullptr) {
        _selectedStampId = 0u;
        if (_tool == PaintTool::Stamp) _tool = PaintTool::Pencil;
    }
    syncDirtyFlag();
    return true;
}

void TilemapEditorModel::syncDirtyFlag()
{
    _document.setDirty(dirty());
}

} // namespace ayt::ay2d::editor

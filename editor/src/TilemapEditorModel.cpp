#include <AY2DEditor/TilemapEditorModel.h>

#include <algorithm>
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
    }
    if (implicitGesture) {
        endGesture();
    }
    return accepted;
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
    if (_history.size() > kMaxHistoryEntries) {
        _history.erase(_history.begin());
        --_cursor;
        if (_savedCursor == 0u) {
            _savedCursor = kUnsaved;
        } else if (_savedCursor != kUnsaved) {
            --_savedCursor;
        }
    }
    syncDirtyFlag();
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

bool TilemapEditorModel::undo()
{
    if (!canUndo()) {
        return false;
    }
    if (_gestureActive) {
        endGesture();
    }
    --_cursor;
    _document.restore(_history[_cursor]);
    syncDirtyFlag();
    return true;
}

bool TilemapEditorModel::redo()
{
    if (!canRedo()) {
        return false;
    }
    if (_gestureActive) {
        endGesture();
    }
    ++_cursor;
    _document.restore(_history[_cursor]);
    syncDirtyFlag();
    return true;
}

void TilemapEditorModel::syncDirtyFlag()
{
    _document.setDirty(dirty());
}

} // namespace ayt::ay2d::editor

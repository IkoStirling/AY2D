#pragma once

#include <AY2DEditor/TilemapDocument.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace ayt::ay2d::editor {

enum class PaintTool : uint8_t {
    Pencil,
    Eraser,
    FloodFill,
};

// Reusable state/command layer for the standalone tool and the later AYEditor
// host. It has no AYUI, window, renderer, or AYEditor dependency.
class TilemapEditorModel {
public:
    static constexpr size_t kMaxHistoryEntries = 128u;

    TilemapEditorModel();

    bool newDocument(uint32_t cols, uint32_t rows,
                     uint32_t tileWidth, uint32_t tileHeight,
                     uint32_t defaultTileId = 0u);
    bool open(const std::string& path, std::string* error = nullptr);
    bool save(const std::string& path = {}, std::string* error = nullptr);

    void setTool(PaintTool tool) noexcept { _tool = tool; }
    [[nodiscard]] PaintTool tool() const noexcept { return _tool; }
    void setSelectedTileId(uint32_t tileId) noexcept { _selectedTileId = tileId; }
    [[nodiscard]] uint32_t selectedTileId() const noexcept {
        return _selectedTileId;
    }

    void beginGesture();
    bool applyAt(uint32_t col, uint32_t row);
    bool endGesture();
    void cancelGesture();

    bool resizeMap(uint32_t cols, uint32_t rows,
                   uint32_t tileWidth, uint32_t tileHeight,
                   uint32_t defaultTileId);
    bool setCollisionFlags(uint32_t tileId, uint32_t flags);
    bool setAnimation(uint32_t tileId, std::vector<TileAnimationFrame> frames);

    bool undo();
    bool redo();
    [[nodiscard]] bool canUndo() const noexcept { return _cursor > 0u; }
    [[nodiscard]] bool canRedo() const noexcept {
        return _cursor + 1u < _history.size();
    }
    [[nodiscard]] bool dirty() const noexcept {
        return _savedCursor == kUnsaved || _cursor != _savedCursor;
    }

    [[nodiscard]] TilemapDocument& document() noexcept { return _document; }
    [[nodiscard]] const TilemapDocument& document() const noexcept {
        return _document;
    }

private:
    static constexpr size_t kUnsaved = (std::numeric_limits<size_t>::max)();

    void resetHistory(bool saved);
    bool commitSnapshot(const TilemapDocument::Snapshot& before);
    void syncDirtyFlag();

    TilemapDocument _document;
    PaintTool _tool = PaintTool::Pencil;
    uint32_t _selectedTileId = 1u;
    std::vector<TilemapDocument::Snapshot> _history;
    size_t _cursor = 0u;
    size_t _savedCursor = kUnsaved;
    bool _gestureActive = false;
    TilemapDocument::Snapshot _gestureBefore;
};

} // namespace ayt::ay2d::editor

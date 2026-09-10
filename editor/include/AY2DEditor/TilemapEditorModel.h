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
    Rectangle,
    Terrain,
    Stamp,
    Shadow,
};

// Reusable state/command layer for the standalone tool and the later AYEditor
// host. It has no AYUI, window, renderer, or AYEditor dependency.
class TilemapEditorModel {
public:
    static constexpr size_t kMaxHistoryEntries = 128u;
    static constexpr size_t kMaxHistoryBytes = 256u * 1024u * 1024u;

    TilemapEditorModel();

    bool newDocument(uint32_t cols, uint32_t rows,
                     uint32_t tileWidth, uint32_t tileHeight,
                     uint32_t defaultTileId = 0u);
    bool open(const std::string& path, std::string* error = nullptr);
    bool save(const std::string& path = {}, std::string* error = nullptr);

    void setTool(PaintTool tool) noexcept { _tool = tool; }
    [[nodiscard]] PaintTool tool() const noexcept { return _tool; }
    void setSelectedTileId(uint32_t tileId) noexcept {
        _selectedTileId = tileId;
        _selectedStampId = 0u;
    }
    [[nodiscard]] uint32_t selectedTileId() const noexcept {
        return _selectedTileId;
    }
    void setSelectedTerrainId(uint32_t terrainId) noexcept {
        _selectedTerrainId = terrainId;
    }
    [[nodiscard]] uint32_t selectedTerrainId() const noexcept {
        return _selectedTerrainId;
    }
    bool setSelectedStampId(uint32_t stampId) noexcept;
    [[nodiscard]] uint32_t selectedStampId() const noexcept {
        return _selectedStampId;
    }
    bool setSelectedShadowMask(uint8_t mask) noexcept;
    [[nodiscard]] uint8_t selectedShadowMask() const noexcept {
        return _selectedShadowMask;
    }

    void beginGesture();
    bool applyAt(uint32_t col, uint32_t row);
    bool applyRectangle(uint32_t firstCol, uint32_t firstRow,
                        uint32_t lastCol, uint32_t lastRow);
    bool endGesture();
    void cancelGesture();

    bool resizeMap(uint32_t cols, uint32_t rows,
                   uint32_t tileWidth, uint32_t tileHeight,
                   uint32_t defaultTileId);
    bool setCollisionFlags(uint32_t tileId, uint32_t flags);
    bool setAnimation(uint32_t tileId, std::vector<TileAnimationFrame> frames);
    bool setActiveLayer(size_t index) noexcept;
    bool addLayer(std::string name);
    bool removeLayer(size_t index);
    bool moveLayer(size_t index, int direction);
    bool renameLayer(size_t index, std::string name);
    bool setLayerVisible(size_t index, bool visible);
    bool addAssetFolder(std::string path);
    bool ensureTileAsset(uint32_t tileId, std::string name = {},
                         std::string folder = "Tiles");
    bool moveTileAsset(uint32_t tileId, std::string folder);
    bool renameTileAsset(uint32_t tileId, std::string name);
    bool setTileAssetPreviewColor(uint32_t tileId, uint32_t rgba);
    bool setTileAssetTint(uint32_t tileId, uint32_t rgba);
    bool importTileAtlas(TileAtlasSource source, std::string folder,
                         std::vector<AtlasTileImport> tiles);
    bool relinkTileAtlasSources(
        const std::map<uint32_t, std::string>& sourcePaths);
    bool setTileStamp(TileStampDefinition definition);
    bool removeTileStamp(uint32_t stampId);
    bool setShadowColor(uint32_t rgba);
    bool setTerrainDefinition(TerrainDefinition definition);
    bool removeTerrainDefinition(uint32_t terrainId);

    bool undo();
    bool redo();
    [[nodiscard]] bool canUndo() const noexcept { return _cursor > 0u; }
    [[nodiscard]] bool canRedo() const noexcept {
        return _cursor + 1u < _history.size();
    }
    [[nodiscard]] bool dirty() const noexcept {
        return _savedCursor == kUnsaved || _cursor != _savedCursor
            || (_gestureActive && _document.dirty());
    }

    [[nodiscard]] TilemapDocument& document() noexcept { return _document; }
    [[nodiscard]] const TilemapDocument& document() const noexcept {
        return _document;
    }

private:
    static constexpr size_t kUnsaved = (std::numeric_limits<size_t>::max)();

    void resetHistory(bool saved);
    bool commitSnapshot(const TilemapDocument::Snapshot& before);
    void pruneHistory();
    [[nodiscard]] static size_t snapshotByteSize(
        const TilemapDocument::Snapshot& snapshot) noexcept;
    void syncDirtyFlag();

    TilemapDocument _document;
    PaintTool _tool = PaintTool::Pencil;
    uint32_t _selectedTileId = 1u;
    uint32_t _selectedTerrainId = 0u;
    uint32_t _selectedStampId = 0u;
    uint8_t _selectedShadowMask = ShadowMask_All;
    std::vector<TilemapDocument::Snapshot> _history;
    size_t _cursor = 0u;
    size_t _savedCursor = kUnsaved;
    bool _gestureActive = false;
    TilemapDocument::Snapshot _gestureBefore;
};

} // namespace ayt::ay2d::editor

#pragma once

#include <AY2DEditor/TilemapDocument.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace ayt::ay2d::editor {

enum class PaintTool : uint8_t {
    Selection,
    Pencil,
    Eraser,
    FloodFill,
    Rectangle,
    RectangleOutline,
    Line,
    Terrain,
    TerrainFill,
    TerrainLine,
    TerrainRectangle,
    TerrainRectangleOutline,
    Stamp,
    Shadow,
    ShadowFill,
    ShadowRectangle,
};

struct TileRegionSelection {
    uint32_t firstCol = 0u;
    uint32_t firstRow = 0u;
    uint32_t lastCol = 0u;
    uint32_t lastRow = 0u;
    bool valid = false;

    [[nodiscard]] uint32_t width() const noexcept {
        return valid ? lastCol - firstCol + 1u : 0u;
    }
    [[nodiscard]] uint32_t height() const noexcept {
        return valid ? lastRow - firstRow + 1u : 0u;
    }
    [[nodiscard]] bool contains(uint32_t col, uint32_t row) const noexcept {
        return valid && col >= firstCol && col <= lastCol
            && row >= firstRow && row <= lastRow;
    }

    bool operator==(const TileRegionSelection&) const = default;
};

struct TileRegionClipboard {
    uint32_t cols = 0u;
    uint32_t rows = 0u;
    std::vector<uint32_t> tiles;
    std::vector<uint32_t> terrainIds;
    std::vector<uint8_t> shadowMasks;

    [[nodiscard]] bool valid() const noexcept {
        const uint64_t cells = static_cast<uint64_t>(cols) * rows;
        return cols != 0u && rows != 0u && cells == tiles.size()
            && cells == terrainIds.size() && cells == shadowMasks.size();
    }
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
    /// Finish any active gesture before saving its contents and history cursor.
    bool save(const std::string& path = {}, std::string* error = nullptr);
    bool importTiledMap(const std::string& path,
                        std::vector<std::string>* warnings = nullptr,
                        std::string* error = nullptr);
    bool importTiledTileset(const std::string& path,
                            std::vector<std::string>* warnings = nullptr,
                            std::string* error = nullptr);
    bool exportTiledMap(const std::string& path,
                        std::vector<std::string>* warnings = nullptr,
                        std::string* error = nullptr) const;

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

    bool setSelection(uint32_t firstCol, uint32_t firstRow,
                      uint32_t lastCol, uint32_t lastRow) noexcept;
    void clearSelection() noexcept { _selection = {}; }
    [[nodiscard]] const TileRegionSelection& selection() const noexcept {
        return _selection;
    }
    [[nodiscard]] bool hasClipboard() const noexcept {
        return _clipboard.valid();
    }
    bool copySelection();
    bool cutSelection();
    bool deleteSelection();
    bool pasteSelection(uint32_t firstCol, uint32_t firstRow);
    bool pasteSelection();
    bool moveSelection(int32_t deltaCols, int32_t deltaRows);
    bool flipSelectionHorizontal();
    bool flipSelectionVertical();
    /// Quarter-turn clockwise in the Y-up tilemap viewport.
    bool rotateSelectionClockwise();
    bool saveSelectionAsStamp(uint32_t stampId, std::string name,
                              bool skipDefaultTiles = true);

    /** Transform the selected saved Stamp about its occupied bounding box.
     * Offsets and semantic terrain IDs stay paired with their tile IDs.
     * Returns false for no selection, a symmetric no-op, or out-of-budget
     * transformed offsets. A change creates one undo step. */
    bool flipSelectedStampHorizontal();
    bool flipSelectedStampVertical();
    /// Quarter-turn a saved stamp clockwise in the Y-up tilemap viewport.
    bool rotateSelectedStampClockwise();

    void beginGesture();
    bool applyAt(uint32_t col, uint32_t row);
    bool applyRectangle(uint32_t firstCol, uint32_t firstRow,
                        uint32_t lastCol, uint32_t lastRow);
    bool applyRectangleOutline(uint32_t firstCol, uint32_t firstRow,
                               uint32_t lastCol, uint32_t lastRow);
    bool applyLine(uint32_t firstCol, uint32_t firstRow,
                   uint32_t lastCol, uint32_t lastRow);
    bool applyTerrainLine(uint32_t firstCol, uint32_t firstRow,
                          uint32_t lastCol, uint32_t lastRow);
    bool applyTerrainRectangle(uint32_t firstCol, uint32_t firstRow,
                               uint32_t lastCol, uint32_t lastRow);
    bool applyTerrainRectangleOutline(uint32_t firstCol, uint32_t firstRow,
                                      uint32_t lastCol, uint32_t lastRow);
    bool applyShadowRectangle(uint32_t firstCol, uint32_t firstRow,
                              uint32_t lastCol, uint32_t lastRow);
    bool endGesture();
    void cancelGesture();

    bool resizeMap(uint32_t cols, uint32_t rows,
                   uint32_t tileWidth, uint32_t tileHeight,
                   uint32_t defaultTileId);
    bool shiftMap(int32_t deltaCols, int32_t deltaRows);
    bool setCollisionFlags(uint32_t tileId, uint32_t flags);
    bool setAnimation(uint32_t tileId, std::vector<TileAnimationFrame> frames);
    [[nodiscard]] uint32_t animationPreviewTileId(
        uint32_t sourceTileId, uint64_t elapsedMs) const noexcept;
    bool setActiveLayer(size_t index) noexcept;
    bool addLayer(std::string name);
    bool duplicateLayer(size_t index);
    bool removeLayer(size_t index);
    bool moveLayer(size_t index, int direction);
    bool renameLayer(size_t index, std::string name);
    bool setLayerVisible(size_t index, bool visible);
    // One undoable replacement on the active layer; semantic terrain cells
    // are excluded even when their resolved tile ID matches the source.
    bool replaceManualTiles(uint32_t fromTileId, uint32_t toTileId);
    // Restrict manual Tile ID replacement to the current map selection.
    bool replaceManualTilesInSelection(uint32_t fromTileId,
                                       uint32_t toTileId);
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
    // Duplicate the selected definition under an unused ID, preserving every
    // cell's terrain provenance. Both actions create one undo step.
    bool duplicateSelectedStamp();
    bool renameSelectedStamp(std::string name);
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
    void restoreHistorySnapshot();
    bool commitSnapshot(const TilemapDocument::Snapshot& before);
    void pruneHistory();
    [[nodiscard]] static size_t snapshotByteSize(
        const TilemapDocument::Snapshot& snapshot) noexcept;
    void syncDirtyFlag();
    [[nodiscard]] TileRegionClipboard captureSelection() const;
    bool writeRegion(const TileRegionClipboard& region,
                     uint32_t firstCol, uint32_t firstRow,
                     bool clearSelectionFirst);
    void clearSelectionCells();
    void validateSelection() noexcept;

    TilemapDocument _document;
    PaintTool _tool = PaintTool::Pencil;
    uint32_t _selectedTileId = 1u;
    uint32_t _selectedTerrainId = 0u;
    uint32_t _selectedStampId = 0u;
    uint8_t _selectedShadowMask = ShadowMask_All;
    TileRegionSelection _selection;
    TileRegionClipboard _clipboard;
    std::vector<TilemapDocument::Snapshot> _history;
    size_t _cursor = 0u;
    size_t _savedCursor = kUnsaved;
    bool _gestureActive = false;
    TilemapDocument::Snapshot _gestureBefore;
};

} // namespace ayt::ay2d::editor

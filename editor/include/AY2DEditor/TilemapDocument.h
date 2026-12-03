#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace ayt::ay2d::editor {

struct TileAnimationFrame {
    uint32_t tileId = 0;
    uint32_t durationMs = 0;

    bool operator==(const TileAnimationFrame&) const = default;
};

// Clockwise neighbor bits used by terrain auto-tiling rules.
// Text rule patterns use the same order: N, NE, E, SE, S, SW, W, NW.
enum TerrainNeighborBit : uint8_t {
    TerrainNeighbor_North = 1u << 0u,
    TerrainNeighbor_NorthEast = 1u << 1u,
    TerrainNeighbor_East = 1u << 2u,
    TerrainNeighbor_SouthEast = 1u << 3u,
    TerrainNeighbor_South = 1u << 4u,
    TerrainNeighbor_SouthWest = 1u << 5u,
    TerrainNeighbor_West = 1u << 6u,
    TerrainNeighbor_NorthWest = 1u << 7u,
};

// Canvas directions are clockwise from the top of the Y-up view. Stored rule
// bits follow the legacy row-down convention, so the view mirrors north/south.
inline constexpr uint8_t kTerrainCanvasDirectionMasks[] = {
    TerrainNeighbor_South, TerrainNeighbor_SouthEast, TerrainNeighbor_East,
    TerrainNeighbor_NorthEast, TerrainNeighbor_North, TerrainNeighbor_NorthWest,
    TerrainNeighbor_West, TerrainNeighbor_SouthWest,
};

// Independent quarter-cell shadow mask. Bit names describe the rendered
// screen-space quadrant of a Tilemap cell.
enum ShadowMaskBit : uint8_t {
    ShadowMask_None = 0u,
    ShadowMask_TopLeft = 1u << 0u,
    ShadowMask_TopRight = 1u << 1u,
    ShadowMask_BottomLeft = 1u << 2u,
    ShadowMask_BottomRight = 1u << 3u,
    ShadowMask_All = 0x0fu,
};

struct AutoTileRule {
    // A rule matches when (neighbors & matchMask) == neighborMask.
    // Bits absent from matchMask are wildcards. More-specific rules win.
    uint8_t matchMask = 0xffu;
    uint8_t neighborMask = 0u;
    uint32_t tileId = 0u;

    bool operator==(const AutoTileRule&) const = default;
};

struct TerrainDefinition {
    // Zero is reserved for "no terrain" in the per-cell authoring layer.
    uint32_t terrainId = 0u;
    std::string name;
    uint32_t fallbackTileId = 0u;
    std::vector<AutoTileRule> rules;

    bool operator==(const TerrainDefinition&) const = default;
};

struct TilemapLayer {
    std::string name;
    bool visible = true;
    std::vector<uint32_t> tiles;
    // Authoring provenance for auto-tiling. Runtime rendering continues to
    // consume the fully resolved `tiles` array.
    std::vector<uint32_t> terrainIds;

    bool operator==(const TilemapLayer&) const = default;
};

enum class TileAtlasLayout : uint8_t {
    Grid,
    Regions,
};

// One imported image plus the layout settings used to slice it. `sourcePath`
// is an authoring reference; project hosts may copy external images into their
// asset root and relink it to a portable, asset-root-relative path on save.
struct TileAtlasSource {
    uint32_t atlasId = 0u;
    std::string name;
    std::string sourcePath;
    uint32_t imageWidth = 0u;
    uint32_t imageHeight = 0u;
    uint32_t tileWidth = 0u;
    uint32_t tileHeight = 0u;
    uint32_t marginX = 0u;
    uint32_t marginY = 0u;
    uint32_t spacingX = 0u;
    uint32_t spacingY = 0u;
    uint32_t columns = 0u;
    uint32_t rows = 0u;
    TileAtlasLayout layout = TileAtlasLayout::Grid;

    bool operator==(const TileAtlasSource&) const = default;
};

struct AtlasTileImport {
    uint32_t tileId = 0u;
    std::string name;
    uint32_t sourceX = 0u;
    uint32_t sourceY = 0u;
    uint32_t sourceWidth = 0u;
    uint32_t sourceHeight = 0u;
    uint32_t previewRgba = 0u;

    bool operator==(const AtlasTileImport&) const = default;
};

// Imported tile identity is separate from its source file. The logical folder
// is project data used by the tile browser; it never implies a disk directory.
struct TileAssetEntry {
    uint32_t tileId = 0;
    std::string name;
    std::string folder = "Tiles";
    // Packed #RRGGBBAA preview tint. Zero means "use generated placeholder".
    uint32_t previewRgba = 0u;
    // Zero means a manually-created tile with no imported image region.
    uint32_t atlasId = 0u;
    // Pixel-space, top-left-origin region in the source image.
    uint32_t sourceX = 0u;
    uint32_t sourceY = 0u;
    uint32_t sourceWidth = 0u;
    uint32_t sourceHeight = 0u;
    // Packed #RRGGBBAA render tint. White with full alpha is unchanged;
    // alpha controls tint strength rather than tile opacity.
    uint32_t tintRgba = 0xffffffffu;

    bool operator==(const TileAssetEntry&) const = default;
};

struct TileStampCell {
    int32_t offsetCol = 0;
    int32_t offsetRow = 0;
    uint32_t tileId = 0u;
    // Nonzero keeps semantic terrain provenance; tileId remains a preview.
    uint32_t terrainId = 0u;
    // Present shadow quadrants replace the target, including explicit zero.
    // Absent keeps shadows unchanged for legacy Stamp definitions.
    std::optional<uint8_t> shadowMask;

    bool operator==(const TileStampCell&) const = default;
};

struct TileStampDefinition {
    uint32_t stampId = 0u;
    std::string name;
    std::vector<TileStampCell> cells;

    bool operator==(const TileStampDefinition&) const = default;
};

class TilemapDocument {
public:
    static constexpr uint64_t kMaxMapCells = 4u * 1024u * 1024u;
    static constexpr size_t kMaxLayerCount = 64u;
    static constexpr uint64_t kMaxStoredLayerCells = 16u * 1024u * 1024u;
    static constexpr uint64_t kMaxAtlasCells = 64u * 1024u;
    static constexpr size_t kMaxAtlasSources = 4096u;
    static constexpr size_t kMaxTileAssets = 256u * 1024u;
    static constexpr size_t kMaxAssetFolders = 4096u;
    static constexpr size_t kMaxTileStamps = 4096u;
    static constexpr size_t kMaxStampCells = 4096u;
    static constexpr int32_t kMaxStampOffset = 4096;

    struct Snapshot {
        uint32_t cols = 0;
        uint32_t rows = 0;
        uint32_t tileWidth = 0;
        uint32_t tileHeight = 0;
        uint32_t defaultTileId = 0;
        size_t activeLayer = 0u;
        std::vector<TilemapLayer> layers;
        std::vector<std::string> assetFolders;
        std::map<uint32_t, TileAssetEntry> tileAssets;
        std::map<uint32_t, TileAtlasSource> tileAtlases;
        std::map<uint32_t, TileStampDefinition> tileStamps;
        std::map<uint32_t, TerrainDefinition> terrains;
        std::vector<uint8_t> shadowMasks;
        uint32_t shadowColorRgba = 0x00000080u;
        std::map<uint32_t, uint32_t> collisionFlags;
        std::map<uint32_t, std::vector<TileAnimationFrame>> animations;

        bool operator==(const Snapshot&) const = default;
    };

    /// Creates a grid using runtime tile dimensions from 1 to 65535 pixels.
    bool create(uint32_t cols, uint32_t rows,
                uint32_t tileWidth, uint32_t tileHeight,
                uint32_t defaultTileId = 0u);
    /// Rejects dimensions outside the runtime size range or stored layer-cell budget.
    bool resize(uint32_t cols, uint32_t rows,
                uint32_t tileWidth, uint32_t tileHeight,
                uint32_t defaultTileId);
    // Translate every layer and the shared shadow mask by whole cells.
    // Cells shifted outside the canvas are clipped; exposed cells use the
    // default tile and no terrain/shadow provenance. A zero or full-canvas
    // shift is rejected. Existing state remains intact on allocation failure.
    bool shift(int32_t deltaCols, int32_t deltaRows);
    /// Load an AY author document from a UTF-8 filesystem path. Failure
    /// leaves the current document unchanged.
    bool load(const std::string& path, std::string* error = nullptr);
    /// Atomically save to a UTF-8 filesystem path. An empty path reuses the
    /// last successful load/save destination. Resize a legacy oversized grid
    /// to runtime tile dimensions before saving.
    bool save(const std::string& path = {}, std::string* error = nullptr);

    [[nodiscard]] uint32_t cols() const noexcept { return _state.cols; }
    [[nodiscard]] uint32_t rows() const noexcept { return _state.rows; }
    [[nodiscard]] uint32_t tileWidth() const noexcept { return _state.tileWidth; }
    [[nodiscard]] uint32_t tileHeight() const noexcept { return _state.tileHeight; }
    [[nodiscard]] uint32_t defaultTileId() const noexcept {
        return _state.defaultTileId;
    }
    [[nodiscard]] bool dirty() const noexcept { return _dirty; }
    [[nodiscard]] const std::string& path() const noexcept { return _path; }

    [[nodiscard]] size_t layerCount() const noexcept {
        return _state.layers.size();
    }
    [[nodiscard]] size_t activeLayerIndex() const noexcept {
        return _state.activeLayer;
    }
    [[nodiscard]] const std::vector<TilemapLayer>& layers() const noexcept {
        return _state.layers;
    }
    bool setActiveLayer(size_t index) noexcept;
    bool addLayer(std::string name);
    // Insert a copy above `index`, preserving tiles, terrain provenance and
    // visibility. Picks a unique name and selects the new layer.
    bool duplicateLayer(size_t index);
    bool removeLayer(size_t index);
    bool moveLayer(size_t index, int direction);
    bool renameLayer(size_t index, std::string name);
    bool setLayerVisible(size_t index, bool visible);

    [[nodiscard]] uint32_t tileAt(uint32_t col, uint32_t row) const noexcept;
    [[nodiscard]] uint32_t tileAtLayer(size_t layer, uint32_t col,
                                       uint32_t row) const noexcept;
    bool paint(uint32_t col, uint32_t row, uint32_t tileId) noexcept;
    // Replace manual tile IDs on the active layer only. Cells owned by a
    // terrain definition are left intact even if their resolved tile matches.
    [[nodiscard]] uint32_t replaceManualTiles(
        uint32_t fromTileId, uint32_t toTileId) noexcept;
    // Inclusive clipped replacement on the active layer. Semantic terrain
    // cells are excluded even if their resolved tile matches the source.
    [[nodiscard]] uint32_t replaceManualTilesInRect(
        uint32_t firstCol, uint32_t firstRow,
        uint32_t lastCol, uint32_t lastRow,
        uint32_t fromTileId, uint32_t toTileId) noexcept;
    uint32_t paintRect(uint32_t firstCol, uint32_t firstRow,
                       uint32_t lastCol, uint32_t lastRow,
                       uint32_t tileId) noexcept;
    // Inclusive one-cell-wide perimeter; clips to map bounds.
    uint32_t paintRectOutline(uint32_t firstCol, uint32_t firstRow,
                              uint32_t lastCol, uint32_t lastRow,
                              uint32_t tileId) noexcept;
    uint32_t paintLine(uint32_t firstCol, uint32_t firstRow,
                       uint32_t lastCol, uint32_t lastRow,
                       uint32_t tileId) noexcept;
    // Inclusive line of terrain provenance; resolves neighboring variants
    // once after the complete stroke. Returns zero for invalid/no-op input.
    uint32_t paintTerrainLine(uint32_t firstCol, uint32_t firstRow,
                              uint32_t lastCol, uint32_t lastRow,
                              uint32_t terrainId) noexcept;
    // Inclusive filled terrain region, clipped to the map. Resolves variants
    // once and returns zero if the definition/region is invalid or unchanged.
    uint32_t paintTerrainRect(uint32_t firstCol, uint32_t firstRow,
                              uint32_t lastCol, uint32_t lastRow,
                              uint32_t terrainId) noexcept;
    // Semantic perimeter; resolves neighboring variants after the full write.
    uint32_t paintTerrainRectOutline(uint32_t firstCol, uint32_t firstRow,
                                     uint32_t lastCol, uint32_t lastRow,
                                     uint32_t terrainId) noexcept;
    // Collect the four-connected source Tile ID region before mutation.
    // Allocation failure returns zero without partially painting the map.
    uint32_t floodFill(uint32_t col, uint32_t row, uint32_t tileId);
    // Fill a four-connected semantic region with a terrain definition.
    // Source terrain cells match provenance; manual cells match tile ID.
    // Collects the region before mutation and returns changed-cell count.
    uint32_t floodFillTerrain(uint32_t col, uint32_t row,
                              uint32_t terrainId);
    [[nodiscard]] uint8_t shadowMaskAt(uint32_t col,
                                       uint32_t row) const noexcept;
    bool paintShadow(uint32_t col, uint32_t row, uint8_t mask) noexcept;
    // Inclusive map-clipped shadow region. Does not touch layer tile data.
    uint32_t paintShadowRect(uint32_t firstCol, uint32_t firstRow,
                             uint32_t lastCol, uint32_t lastRow,
                             uint8_t mask) noexcept;
    // Replace one four-connected region of identical shadow masks. Collects
    // the region before mutation; invalid masks or allocation failure leave
    // the document unchanged and return zero.
    uint32_t floodFillShadow(uint32_t col, uint32_t row, uint8_t mask);
    bool setShadowColor(uint32_t rgba) noexcept;
    [[nodiscard]] uint32_t shadowColor() const noexcept {
        return _state.shadowColorRgba;
    }
    [[nodiscard]] const std::vector<uint8_t>& shadowMasks() const noexcept {
        return _state.shadowMasks;
    }
    bool paintTerrain(uint32_t col, uint32_t row, uint32_t terrainId) noexcept;
    [[nodiscard]] uint32_t terrainAt(uint32_t col,
                                     uint32_t row) const noexcept;
    [[nodiscard]] uint32_t terrainAtLayer(size_t layer, uint32_t col,
                                          uint32_t row) const noexcept;
    [[nodiscard]] uint8_t terrainNeighborMask(
        size_t layer, uint32_t col, uint32_t row) const noexcept;
    bool setTerrainDefinition(TerrainDefinition definition);
    bool removeTerrainDefinition(uint32_t terrainId);
    [[nodiscard]] const TerrainDefinition* terrainDefinition(
        uint32_t terrainId) const noexcept;
    [[nodiscard]] const std::map<uint32_t, TerrainDefinition>&
        terrains() const noexcept {
        return _state.terrains;
    }
    bool setCollisionFlags(uint32_t tileId, uint32_t flags);
    bool setAnimation(uint32_t sourceTileId,
                      std::vector<TileAnimationFrame> frames);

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
    // Paints a mixed manual/terrain Stamp with one neighbor resolution pass.
    uint32_t paintStamp(uint32_t firstCol, uint32_t firstRow,
                        uint32_t stampId) noexcept;
    bool removeTileStamp(uint32_t stampId);
    [[nodiscard]] const std::vector<std::string>& assetFolders() const noexcept {
        return _state.assetFolders;
    }
    [[nodiscard]] const std::map<uint32_t, TileAssetEntry>&
        tileAssets() const noexcept {
        return _state.tileAssets;
    }
    [[nodiscard]] const TileAssetEntry* tileAsset(uint32_t tileId) const noexcept;
    [[nodiscard]] const TileAtlasSource* tileAtlas(
        uint32_t atlasId) const noexcept;
    [[nodiscard]] const std::map<uint32_t, TileAtlasSource>&
        tileAtlases() const noexcept {
        return _state.tileAtlases;
    }
    [[nodiscard]] const TileStampDefinition* tileStamp(
        uint32_t stampId) const noexcept;
    [[nodiscard]] const std::map<uint32_t, TileStampDefinition>&
        tileStamps() const noexcept {
        return _state.tileStamps;
    }
    [[nodiscard]] static std::string normalizeAssetFolder(std::string path);
    [[nodiscard]] static bool assetFolderContains(
        const std::string& parent, const std::string& candidate) noexcept;

    [[nodiscard]] uint32_t collisionFlagsFor(uint32_t tileId) const noexcept;
    [[nodiscard]] const std::map<uint32_t, uint32_t>& collisionFlags() const noexcept {
        return _state.collisionFlags;
    }
    [[nodiscard]] const std::map<uint32_t,
        std::vector<TileAnimationFrame>>& animations() const noexcept {
        return _state.animations;
    }

    [[nodiscard]] const Snapshot& snapshot() const noexcept { return _state; }
    void restore(const Snapshot& snapshot, bool dirty = true);
    void setDirty(bool dirty) noexcept { _dirty = dirty; }

private:
    bool initialize(uint32_t cols, uint32_t rows,
                    uint32_t tileWidth, uint32_t tileHeight,
                    uint32_t defaultTileId);
    [[nodiscard]] size_t indexOf(uint32_t col, uint32_t row) const noexcept;
    static bool validDimensions(uint32_t cols, uint32_t rows,
                                uint32_t tileWidth,
                                uint32_t tileHeight) noexcept;
    [[nodiscard]] uint32_t resolveTerrainTile(
        size_t layer, uint32_t col, uint32_t row) const noexcept;
    uint32_t refreshTerrainNeighborhood(size_t layer, uint32_t col,
                                        uint32_t row) noexcept;
    uint32_t refreshTerrains(size_t layer,
                             uint32_t terrainId = 0u) noexcept;

    std::string _path;
    Snapshot _state;
    bool _dirty = false;
};

} // namespace ayt::ay2d::editor

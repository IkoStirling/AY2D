#include <AY2DEditor/TilemapDocument.h>
#include <AY2DEditor/TileLineRaster.h>
#include <AY2DEditor/TileRectOutline.h>

#include <AYIO/File.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <new>
#include <set>
#include <utility>

namespace ayt::ay2d::editor {
namespace {

void setError(std::string* error, const std::string& message)
{
    if (error != nullptr) {
        *error = message;
    }
}

bool validRuntimeTileSize(uint32_t width, uint32_t height) noexcept
{
    constexpr auto maxSize = (std::numeric_limits<uint16_t>::max)();
    return width > 0u && height > 0u && width <= maxSize && height <= maxSize;
}

std::string documentName(const std::string& path)
{
    const auto encoded = std::filesystem::u8path(path).filename().generic_u8string();
    std::string name(encoded.begin(), encoded.end());
    for (int i = 0; i < 2; ++i) {
        const size_t dot = name.find_last_of('.');
        if (dot == std::string::npos) {
            break;
        }
        name.resize(dot);
    }
    return name;
}

uint8_t bitCount(uint8_t value) noexcept
{
    uint8_t count = 0u;
    while (value != 0u) {
        count = static_cast<uint8_t>(count + (value & 1u));
        value = static_cast<uint8_t>(value >> 1u);
    }
    return count;
}

bool validAtlasSource(const TileAtlasSource& source) noexcept
{
    if (source.imageWidth == 0u || source.imageHeight == 0u) {
        return false;
    }
    if (source.layout == TileAtlasLayout::Regions) {
        return source.tileWidth == 0u && source.tileHeight == 0u
            && source.marginX == 0u && source.marginY == 0u
            && source.spacingX == 0u && source.spacingY == 0u
            && source.columns == 0u && source.rows == 0u;
    }
    if (source.tileWidth == 0u || source.tileHeight == 0u
        || source.columns == 0u || source.rows == 0u
        || static_cast<uint64_t>(source.columns) * source.rows
            > TilemapDocument::kMaxAtlasCells) return false;
    const uint64_t pitchX = static_cast<uint64_t>(source.tileWidth)
        + source.spacingX;
    const uint64_t pitchY = static_cast<uint64_t>(source.tileHeight)
        + source.spacingY;
    const uint64_t right = static_cast<uint64_t>(source.marginX)
        + (source.columns - 1u) * pitchX + source.tileWidth;
    const uint64_t bottom = static_cast<uint64_t>(source.marginY)
        + (source.rows - 1u) * pitchY + source.tileHeight;
    return right <= source.imageWidth && bottom <= source.imageHeight;
}

} // namespace

bool TilemapDocument::validDimensions(uint32_t cols, uint32_t rows,
                                      uint32_t tileWidth,
                                      uint32_t tileHeight) noexcept
{
    const uint64_t count = static_cast<uint64_t>(cols) * rows;
    return cols > 0u && rows > 0u && tileWidth > 0u && tileHeight > 0u
        && count <= kMaxMapCells;
}

size_t TilemapDocument::indexOf(uint32_t col, uint32_t row) const noexcept
{
    return static_cast<size_t>(row) * _state.cols + col;
}

bool TilemapDocument::create(uint32_t cols, uint32_t rows,
                            uint32_t tileWidth, uint32_t tileHeight,
                            uint32_t defaultTileId)
{
    return validRuntimeTileSize(tileWidth, tileHeight)
        && initialize(cols, rows, tileWidth, tileHeight, defaultTileId);
}

bool TilemapDocument::initialize(uint32_t cols, uint32_t rows,
                                 uint32_t tileWidth, uint32_t tileHeight,
                                 uint32_t defaultTileId)
{
    if (!validDimensions(cols, rows, tileWidth, tileHeight)) {
        return false;
    }
    _path.clear();
    _state = {};
    _state.cols = cols;
    _state.rows = rows;
    _state.tileWidth = tileWidth;
    _state.tileHeight = tileHeight;
    _state.defaultTileId = defaultTileId;
    _state.shadowMasks.assign(static_cast<size_t>(cols) * rows,
                              ShadowMask_None);
    TilemapLayer base;
    base.name = "Ground";
    base.tiles.assign(static_cast<size_t>(cols) * rows, defaultTileId);
    base.terrainIds.assign(static_cast<size_t>(cols) * rows, 0u);
    _state.layers.push_back(std::move(base));
    _state.assetFolders.push_back("Tiles");
    _state.tileAssets.emplace(defaultTileId, TileAssetEntry{
        defaultTileId, defaultTileId == 0u ? "Empty" :
            "Tile " + std::to_string(defaultTileId), "Tiles", 0u});
    if (defaultTileId != 1u) {
        _state.tileAssets.emplace(1u, TileAssetEntry{
            1u, "Tile 1", "Tiles", 0u});
    }
    _state.activeLayer = 0u;
    _dirty = true;
    return true;
}

bool TilemapDocument::resize(uint32_t cols, uint32_t rows,
                             uint32_t tileWidth, uint32_t tileHeight,
                             uint32_t defaultTileId)
{
    if (!validRuntimeTileSize(tileWidth, tileHeight)
        || !validDimensions(cols, rows, tileWidth, tileHeight)
        || static_cast<uint64_t>(cols) * rows * _state.layers.size() > kMaxStoredLayerCells) {
        return false;
    }
    Snapshot next = _state;
    next.cols = cols;
    next.rows = rows;
    next.tileWidth = tileWidth;
    next.tileHeight = tileHeight;
    next.defaultTileId = defaultTileId;
    const uint32_t copyCols = std::min(cols, _state.cols);
    const uint32_t copyRows = std::min(rows, _state.rows);
    std::vector<uint8_t> resizedShadows(
        static_cast<size_t>(cols) * rows, ShadowMask_None);
    for (uint32_t row = 0u; row < copyRows; ++row) {
        for (uint32_t col = 0u; col < copyCols; ++col) {
            resizedShadows[static_cast<size_t>(row) * cols + col] =
                _state.shadowMasks[indexOf(col, row)];
        }
    }
    next.shadowMasks = std::move(resizedShadows);
    for (size_t layerIndex = 0u; layerIndex < next.layers.size();
         ++layerIndex) {
        std::vector<uint32_t> resized(
            static_cast<size_t>(cols) * rows, defaultTileId);
        std::vector<uint32_t> resizedTerrains(
            static_cast<size_t>(cols) * rows, 0u);
        const std::vector<uint32_t>& source =
            _state.layers[layerIndex].tiles;
        const std::vector<uint32_t>& sourceTerrains =
            _state.layers[layerIndex].terrainIds;
        for (uint32_t row = 0; row < copyRows; ++row) {
            for (uint32_t col = 0; col < copyCols; ++col) {
                const size_t destination =
                    static_cast<size_t>(row) * cols + col;
                const size_t sourceIndex = indexOf(col, row);
                resized[destination] = source[sourceIndex];
                if (sourceIndex < sourceTerrains.size()) {
                    resizedTerrains[destination] = sourceTerrains[sourceIndex];
                }
            }
        }
        next.layers[layerIndex].tiles = std::move(resized);
        next.layers[layerIndex].terrainIds = std::move(resizedTerrains);
    }
    if (next == _state) {
        return true;
    }
    _state = std::move(next);
    for (size_t layer = 0u; layer < _state.layers.size(); ++layer) {
        refreshTerrains(layer);
    }
    _dirty = true;
    return true;
}

bool TilemapDocument::shift(int32_t deltaCols, int32_t deltaRows)
{
    if (_state.cols == 0u || _state.rows == 0u
        || (deltaCols == 0 && deltaRows == 0)
        || static_cast<int64_t>(deltaCols) <= -static_cast<int64_t>(_state.cols)
        || static_cast<int64_t>(deltaCols) >= static_cast<int64_t>(_state.cols)
        || static_cast<int64_t>(deltaRows) <= -static_cast<int64_t>(_state.rows)
        || static_cast<int64_t>(deltaRows) >= static_cast<int64_t>(_state.rows)) {
        return false;
    }
    Snapshot next = _state;
    const size_t cellCount = static_cast<size_t>(_state.cols) * _state.rows;
    next.shadowMasks.assign(cellCount, ShadowMask_None);
    for (TilemapLayer& layer : next.layers) {
        layer.tiles.assign(cellCount, _state.defaultTileId);
        layer.terrainIds.assign(cellCount, 0u);
    }
    for (uint32_t row = 0u; row < _state.rows; ++row) {
        for (uint32_t col = 0u; col < _state.cols; ++col) {
            const int64_t targetCol = static_cast<int64_t>(col) + deltaCols;
            const int64_t targetRow = static_cast<int64_t>(row) + deltaRows;
            if (targetCol < 0 || targetRow < 0
                || targetCol >= _state.cols || targetRow >= _state.rows) {
                continue;
            }
            const size_t source = indexOf(col, row);
            const size_t target = static_cast<size_t>(targetRow) * _state.cols
                + static_cast<size_t>(targetCol);
            next.shadowMasks[target] = _state.shadowMasks[source];
            for (size_t layerIndex = 0u; layerIndex < next.layers.size(); ++layerIndex) {
                next.layers[layerIndex].tiles[target] =
                    _state.layers[layerIndex].tiles[source];
                next.layers[layerIndex].terrainIds[target] =
                    _state.layers[layerIndex].terrainIds[source];
            }
        }
    }
    _state = std::move(next);
    for (size_t layer = 0u; layer < _state.layers.size(); ++layer) {
        refreshTerrains(layer);
    }
    _dirty = true;
    return true;
}

bool TilemapDocument::setActiveLayer(size_t index) noexcept
{
    if (index >= _state.layers.size()) {
        return false;
    }
    _state.activeLayer = index;
    return true;
}

bool TilemapDocument::addLayer(std::string name)
{
    const uint64_t cellsPerLayer = static_cast<uint64_t>(_state.cols)
        * _state.rows;
    if (_state.layers.size() >= kMaxLayerCount
        || cellsPerLayer * (_state.layers.size() + 1u)
            > kMaxStoredLayerCells) {
        return false;
    }
    if (name.empty()) {
        name = "Layer " + std::to_string(_state.layers.size() + 1u);
    }
    const auto duplicate = std::find_if(
        _state.layers.begin(), _state.layers.end(),
        [&name](const TilemapLayer& layer) { return layer.name == name; });
    if (duplicate != _state.layers.end()) {
        return false;
    }
    TilemapLayer layer;
    layer.name = std::move(name);
    layer.tiles.assign(static_cast<size_t>(_state.cols) * _state.rows,
                       _state.defaultTileId);
    layer.terrainIds.assign(static_cast<size_t>(_state.cols) * _state.rows,
                            0u);
    _state.layers.push_back(std::move(layer));
    _state.activeLayer = _state.layers.size() - 1u;
    _dirty = true;
    return true;
}

bool TilemapDocument::duplicateLayer(size_t index)
{
    const uint64_t cellsPerLayer = static_cast<uint64_t>(_state.cols)
        * _state.rows;
    if (index >= _state.layers.size()
        || _state.layers.size() >= kMaxLayerCount
        || cellsPerLayer * (_state.layers.size() + 1u)
            > kMaxStoredLayerCells) return false;
    try {
        TilemapLayer copy = _state.layers[index];
        const std::string baseName = copy.name + " Copy";
        copy.name = baseName;
        const auto nameExists = [this](const std::string& name) {
            return std::any_of(_state.layers.begin(), _state.layers.end(),
                [&name](const TilemapLayer& layer) {
                    return layer.name == name;
                });
        };
        for (size_t suffix = 2u; nameExists(copy.name); ++suffix) {
            copy.name = baseName + " " + std::to_string(suffix);
        }
        _state.layers.insert(_state.layers.begin()
            + static_cast<std::ptrdiff_t>(index + 1u), std::move(copy));
    } catch (const std::bad_alloc&) {
        return false;
    }
    _state.activeLayer = index + 1u;
    _dirty = true;
    return true;
}

bool TilemapDocument::removeLayer(size_t index)
{
    if (_state.layers.size() <= 1u || index >= _state.layers.size()) {
        return false;
    }
    _state.layers.erase(_state.layers.begin()
        + static_cast<std::ptrdiff_t>(index));
    if (_state.activeLayer > index) {
        --_state.activeLayer;
    } else if (_state.activeLayer >= _state.layers.size()) {
        _state.activeLayer = _state.layers.size() - 1u;
    }
    _dirty = true;
    return true;
}

bool TilemapDocument::moveLayer(size_t index, int direction)
{
    if (index >= _state.layers.size() || direction == 0) {
        return false;
    }
    const int target = static_cast<int>(index) + (direction < 0 ? -1 : 1);
    if (target < 0 || target >= static_cast<int>(_state.layers.size())) {
        return false;
    }
    const size_t targetIndex = static_cast<size_t>(target);
    std::swap(_state.layers[index], _state.layers[targetIndex]);
    if (_state.activeLayer == index) {
        _state.activeLayer = targetIndex;
    } else if (_state.activeLayer == targetIndex) {
        _state.activeLayer = index;
    }
    _dirty = true;
    return true;
}

bool TilemapDocument::renameLayer(size_t index, std::string name)
{
    if (index >= _state.layers.size() || name.empty()
        || _state.layers[index].name == name) {
        return false;
    }
    const auto duplicate = std::find_if(
        _state.layers.begin(), _state.layers.end(),
        [&name](const TilemapLayer& layer) { return layer.name == name; });
    if (duplicate != _state.layers.end()) {
        return false;
    }
    _state.layers[index].name = std::move(name);
    _dirty = true;
    return true;
}

bool TilemapDocument::setLayerVisible(size_t index, bool visible)
{
    if (index >= _state.layers.size()
        || _state.layers[index].visible == visible) {
        return false;
    }
    _state.layers[index].visible = visible;
    _dirty = true;
    return true;
}

uint32_t TilemapDocument::tileAt(uint32_t col, uint32_t row) const noexcept
{
    return tileAtLayer(_state.activeLayer, col, row);
}

uint32_t TilemapDocument::tileAtLayer(size_t layer, uint32_t col,
                                      uint32_t row) const noexcept
{
    if (col >= _state.cols || row >= _state.rows) {
        return _state.defaultTileId;
    }
    if (layer >= _state.layers.size()) {
        return _state.defaultTileId;
    }
    return _state.layers[layer].tiles[indexOf(col, row)];
}

uint32_t TilemapDocument::terrainAt(uint32_t col, uint32_t row) const noexcept
{
    return terrainAtLayer(_state.activeLayer, col, row);
}

uint32_t TilemapDocument::terrainAtLayer(size_t layer, uint32_t col,
                                         uint32_t row) const noexcept
{
    if (layer >= _state.layers.size() || col >= _state.cols
        || row >= _state.rows) {
        return 0u;
    }
    const std::vector<uint32_t>& terrainIds = _state.layers[layer].terrainIds;
    const size_t index = indexOf(col, row);
    return index < terrainIds.size() ? terrainIds[index] : 0u;
}

uint8_t TilemapDocument::terrainNeighborMask(
    size_t layer, uint32_t col, uint32_t row) const noexcept
{
    const uint32_t terrainId = terrainAtLayer(layer, col, row);
    if (terrainId == 0u) return 0u;
    struct Neighbor {
        int dx;
        int dy;
        uint8_t bit;
    };
    constexpr Neighbor neighbors[] = {
        {0, -1, TerrainNeighbor_North},
        {1, -1, TerrainNeighbor_NorthEast},
        {1, 0, TerrainNeighbor_East},
        {1, 1, TerrainNeighbor_SouthEast},
        {0, 1, TerrainNeighbor_South},
        {-1, 1, TerrainNeighbor_SouthWest},
        {-1, 0, TerrainNeighbor_West},
        {-1, -1, TerrainNeighbor_NorthWest},
    };
    uint8_t result = 0u;
    for (const Neighbor& neighbor : neighbors) {
        const int x = static_cast<int>(col) + neighbor.dx;
        const int y = static_cast<int>(row) + neighbor.dy;
        if (x >= 0 && y >= 0
            && x < static_cast<int>(_state.cols)
            && y < static_cast<int>(_state.rows)
            && terrainAtLayer(layer, static_cast<uint32_t>(x),
                              static_cast<uint32_t>(y)) == terrainId) {
            result = static_cast<uint8_t>(result | neighbor.bit);
        }
    }
    return result;
}

uint32_t TilemapDocument::resolveTerrainTile(
    size_t layer, uint32_t col, uint32_t row) const noexcept
{
    const uint32_t terrainId = terrainAtLayer(layer, col, row);
    const TerrainDefinition* definition = terrainDefinition(terrainId);
    if (definition == nullptr) return _state.defaultTileId;
    const uint8_t neighbors = terrainNeighborMask(layer, col, row);
    const AutoTileRule* best = nullptr;
    uint8_t bestSpecificity = 0u;
    for (const AutoTileRule& rule : definition->rules) {
        if ((neighbors & rule.matchMask) != rule.neighborMask) continue;
        const uint8_t specificity = bitCount(rule.matchMask);
        if (best == nullptr || specificity > bestSpecificity) {
            best = &rule;
            bestSpecificity = specificity;
        }
    }
    return best == nullptr ? definition->fallbackTileId : best->tileId;
}

uint32_t TilemapDocument::refreshTerrainNeighborhood(
    size_t layer, uint32_t col, uint32_t row) noexcept
{
    if (layer >= _state.layers.size()) return 0u;
    uint32_t changed = 0u;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int x = static_cast<int>(col) + dx;
            const int y = static_cast<int>(row) + dy;
            if (x < 0 || y < 0 || x >= static_cast<int>(_state.cols)
                || y >= static_cast<int>(_state.rows)) continue;
            const uint32_t cellCol = static_cast<uint32_t>(x);
            const uint32_t cellRow = static_cast<uint32_t>(y);
            if (terrainAtLayer(layer, cellCol, cellRow) == 0u) continue;
            uint32_t& tile = _state.layers[layer].tiles[indexOf(
                cellCol, cellRow)];
            const uint32_t resolved = resolveTerrainTile(
                layer, cellCol, cellRow);
            if (tile != resolved) {
                tile = resolved;
                ++changed;
            }
        }
    }
    return changed;
}

uint32_t TilemapDocument::refreshTerrains(size_t layer,
                                          uint32_t terrainId) noexcept
{
    if (layer >= _state.layers.size()) return 0u;
    uint32_t changed = 0u;
    for (uint32_t row = 0u; row < _state.rows; ++row) {
        for (uint32_t col = 0u; col < _state.cols; ++col) {
            const uint32_t cellTerrain = terrainAtLayer(layer, col, row);
            if (cellTerrain == 0u
                || (terrainId != 0u && cellTerrain != terrainId)) continue;
            uint32_t& tile = _state.layers[layer].tiles[indexOf(col, row)];
            const uint32_t resolved = resolveTerrainTile(layer, col, row);
            if (tile != resolved) {
                tile = resolved;
                ++changed;
            }
        }
    }
    return changed;
}

bool TilemapDocument::paint(uint32_t col, uint32_t row,
                            uint32_t tileId) noexcept
{
    if (col >= _state.cols || row >= _state.rows) {
        return false;
    }
    TilemapLayer& layer = _state.layers[_state.activeLayer];
    const size_t index = indexOf(col, row);
    uint32_t& current = layer.tiles[index];
    const bool hadTerrain = index < layer.terrainIds.size()
        && layer.terrainIds[index] != 0u;
    if (current == tileId && !hadTerrain) {
        return true;
    }
    current = tileId;
    if (hadTerrain) {
        layer.terrainIds[index] = 0u;
        refreshTerrainNeighborhood(_state.activeLayer, col, row);
    }
    _dirty = true;
    return true;
}

uint32_t TilemapDocument::replaceManualTiles(
    uint32_t fromTileId, uint32_t toTileId) noexcept
{
    if (_state.cols == 0u || _state.rows == 0u) return 0u;
    return replaceManualTilesInRect(
        0u, 0u, _state.cols - 1u, _state.rows - 1u,
        fromTileId, toTileId);
}

uint32_t TilemapDocument::replaceManualTilesInRect(
    uint32_t firstCol, uint32_t firstRow,
    uint32_t lastCol, uint32_t lastRow,
    uint32_t fromTileId, uint32_t toTileId) noexcept
{
    if (fromTileId == toTileId || _state.layers.empty()
        || _state.cols == 0u || _state.rows == 0u) return 0u;
    const uint32_t minCol = std::min(firstCol, lastCol);
    const uint32_t minRow = std::min(firstRow, lastRow);
    if (minCol >= _state.cols || minRow >= _state.rows) return 0u;
    const uint32_t maxCol = std::min(std::max(firstCol, lastCol),
                                     _state.cols - 1u);
    const uint32_t maxRow = std::min(std::max(firstRow, lastRow),
                                     _state.rows - 1u);
    TilemapLayer& layer = _state.layers[_state.activeLayer];
    const size_t cellCount = static_cast<size_t>(_state.cols) * _state.rows;
    if (layer.tiles.size() != cellCount
        || layer.terrainIds.size() != cellCount) return 0u;
    uint32_t changed = 0u;
    for (uint32_t row = minRow; row <= maxRow; ++row) {
        for (uint32_t col = minCol; col <= maxCol; ++col) {
            const size_t index = indexOf(col, row);
            if (layer.tiles[index] != fromTileId
                || layer.terrainIds[index] != 0u) continue;
            layer.tiles[index] = toTileId;
            ++changed;
        }
    }
    _dirty = _dirty || changed != 0u;
    return changed;
}

bool TilemapDocument::paintTerrain(uint32_t col, uint32_t row,
                                   uint32_t terrainId) noexcept
{
    if (col >= _state.cols || row >= _state.rows
        || terrainDefinition(terrainId) == nullptr) {
        return false;
    }
    TilemapLayer& layer = _state.layers[_state.activeLayer];
    const size_t index = indexOf(col, row);
    const bool provenanceChanged = layer.terrainIds[index] != terrainId;
    layer.terrainIds[index] = terrainId;
    const uint32_t resolvedChanged = refreshTerrainNeighborhood(
        _state.activeLayer, col, row);
    if (provenanceChanged || resolvedChanged > 0u) {
        _dirty = true;
    }
    return true;
}

uint32_t TilemapDocument::paintRect(uint32_t firstCol, uint32_t firstRow,
                                    uint32_t lastCol, uint32_t lastRow,
                                    uint32_t tileId) noexcept
{
    if (_state.cols == 0u || _state.rows == 0u) {
        return 0u;
    }
    uint32_t minCol = std::min(firstCol, lastCol);
    uint32_t maxCol = std::max(firstCol, lastCol);
    uint32_t minRow = std::min(firstRow, lastRow);
    uint32_t maxRow = std::max(firstRow, lastRow);
    if (minCol >= _state.cols || minRow >= _state.rows) {
        return 0u;
    }
    maxCol = std::min(maxCol, _state.cols - 1u);
    maxRow = std::min(maxRow, _state.rows - 1u);

    uint32_t changed = 0u;
    for (uint32_t row = minRow; row <= maxRow; ++row) {
        for (uint32_t col = minCol; col <= maxCol; ++col) {
            TilemapLayer& layer = _state.layers[_state.activeLayer];
            const size_t index = indexOf(col, row);
            uint32_t& current = layer.tiles[index];
            const bool hadTerrain = layer.terrainIds[index] != 0u;
            if (current == tileId && !hadTerrain) {
                continue;
            }
            current = tileId;
            layer.terrainIds[index] = 0u;
            ++changed;
        }
    }
    if (changed > 0u) {
        changed += refreshTerrains(_state.activeLayer);
    }
    _dirty = _dirty || changed > 0u;
    return changed;
}

uint32_t TilemapDocument::paintRectOutline(
    uint32_t firstCol, uint32_t firstRow,
    uint32_t lastCol, uint32_t lastRow, uint32_t tileId) noexcept
{
    if (_state.cols == 0u || _state.rows == 0u) return 0u;
    const uint32_t minCol = std::min(firstCol, lastCol);
    const uint32_t minRow = std::min(firstRow, lastRow);
    if (minCol >= _state.cols || minRow >= _state.rows) return 0u;
    const uint32_t maxCol = std::min(std::max(firstCol, lastCol),
                                     _state.cols - 1u);
    const uint32_t maxRow = std::min(std::max(firstRow, lastRow),
                                     _state.rows - 1u);
    TilemapLayer& layer = _state.layers[_state.activeLayer];
    uint32_t changed = 0u;
    forEachTileRectOutlineCell(minCol, minRow, maxCol, maxRow,
        [&](uint32_t col, uint32_t row) {
            const size_t index = indexOf(col, row);
            if (layer.tiles[index] == tileId && layer.terrainIds[index] == 0u) {
                return;
            }
            layer.tiles[index] = tileId;
            layer.terrainIds[index] = 0u;
            ++changed;
        });
    if (changed > 0u) changed += refreshTerrains(_state.activeLayer);
    _dirty = _dirty || changed > 0u;
    return changed;
}

uint32_t TilemapDocument::paintLine(uint32_t firstCol, uint32_t firstRow,
                                    uint32_t lastCol, uint32_t lastRow,
                                    uint32_t tileId) noexcept
{
    if (firstCol >= _state.cols || firstRow >= _state.rows
        || lastCol >= _state.cols || lastRow >= _state.rows) return 0u;

    uint32_t changed = 0u;
    TilemapLayer& layer = _state.layers[_state.activeLayer];
    forEachTileLineCell(firstCol, firstRow, lastCol, lastRow,
        [&](uint32_t col, uint32_t row) {
            const size_t index = indexOf(col, row);
            if (layer.tiles[index] == tileId && layer.terrainIds[index] == 0u) {
                return;
            }
            layer.tiles[index] = tileId;
            layer.terrainIds[index] = 0u;
            ++changed;
        });
    if (changed > 0u) changed += refreshTerrains(_state.activeLayer);
    _dirty = _dirty || changed > 0u;
    return changed;
}

uint32_t TilemapDocument::paintTerrainLine(
    uint32_t firstCol, uint32_t firstRow,
    uint32_t lastCol, uint32_t lastRow,
    uint32_t terrainId) noexcept
{
    if (firstCol >= _state.cols || firstRow >= _state.rows
        || lastCol >= _state.cols || lastRow >= _state.rows
        || terrainDefinition(terrainId) == nullptr) return 0u;

    uint32_t changed = 0u;
    TilemapLayer& layer = _state.layers[_state.activeLayer];
    forEachTileLineCell(firstCol, firstRow, lastCol, lastRow,
        [&](uint32_t col, uint32_t row) {
            uint32_t& provenance = layer.terrainIds[indexOf(col, row)];
            if (provenance == terrainId) return;
            provenance = terrainId;
            ++changed;
        });
    if (changed > 0u) {
        changed += refreshTerrains(_state.activeLayer);
        _dirty = true;
    }
    return changed;
}

uint32_t TilemapDocument::paintTerrainRect(
    uint32_t firstCol, uint32_t firstRow,
    uint32_t lastCol, uint32_t lastRow,
    uint32_t terrainId) noexcept
{
    if (_state.cols == 0u || _state.rows == 0u
        || terrainDefinition(terrainId) == nullptr) return 0u;
    const uint32_t minCol = std::min(firstCol, lastCol);
    const uint32_t minRow = std::min(firstRow, lastRow);
    if (minCol >= _state.cols || minRow >= _state.rows) return 0u;
    const uint32_t maxCol = std::min(std::max(firstCol, lastCol),
                                     _state.cols - 1u);
    const uint32_t maxRow = std::min(std::max(firstRow, lastRow),
                                     _state.rows - 1u);
    uint32_t changed = 0u;
    TilemapLayer& layer = _state.layers[_state.activeLayer];
    for (uint32_t row = minRow; row <= maxRow; ++row) {
        for (uint32_t col = minCol; col <= maxCol; ++col) {
            uint32_t& provenance = layer.terrainIds[indexOf(col, row)];
            if (provenance == terrainId) continue;
            provenance = terrainId;
            ++changed;
        }
    }
    if (changed > 0u) {
        changed += refreshTerrains(_state.activeLayer);
        _dirty = true;
    }
    return changed;
}

uint32_t TilemapDocument::paintTerrainRectOutline(
    uint32_t firstCol, uint32_t firstRow,
    uint32_t lastCol, uint32_t lastRow, uint32_t terrainId) noexcept
{
    if (_state.cols == 0u || _state.rows == 0u
        || terrainDefinition(terrainId) == nullptr) return 0u;
    const uint32_t minCol = std::min(firstCol, lastCol);
    const uint32_t minRow = std::min(firstRow, lastRow);
    if (minCol >= _state.cols || minRow >= _state.rows) return 0u;
    const uint32_t maxCol = std::min(std::max(firstCol, lastCol),
                                     _state.cols - 1u);
    const uint32_t maxRow = std::min(std::max(firstRow, lastRow),
                                     _state.rows - 1u);
    TilemapLayer& layer = _state.layers[_state.activeLayer];
    uint32_t changed = 0u;
    forEachTileRectOutlineCell(minCol, minRow, maxCol, maxRow,
        [&](uint32_t col, uint32_t row) {
            uint32_t& provenance = layer.terrainIds[indexOf(col, row)];
            if (provenance == terrainId) return;
            provenance = terrainId;
            ++changed;
        });
    if (changed > 0u) {
        changed += refreshTerrains(_state.activeLayer);
        _dirty = true;
    }
    return changed;
}

uint32_t TilemapDocument::floodFill(uint32_t col, uint32_t row,
                                    uint32_t tileId)
{
    if (col >= _state.cols || row >= _state.rows) {
        return 0u;
    }
    const uint32_t replaced = tileAt(col, row);
    if (replaced == tileId && terrainAt(col, row) == 0u) {
        return 0u;
    }
    const size_t cellCount = static_cast<size_t>(_state.cols) * _state.rows;
    std::vector<uint8_t> visited;
    std::vector<size_t> region;
    try {
        visited.assign(cellCount, 0u);
        region.push_back(indexOf(col, row));
        visited[region.front()] = 1u;
        for (size_t cursor = 0u; cursor < region.size(); ++cursor) {
            const size_t index = region[cursor];
            const uint32_t x = static_cast<uint32_t>(index % _state.cols);
            const uint32_t y = static_cast<uint32_t>(index / _state.cols);
            const auto enqueue = [&](uint32_t nx, uint32_t ny) {
                const size_t next = indexOf(nx, ny);
                if (visited[next] != 0u) return;
                visited[next] = 1u;
                if (tileAt(nx, ny) == replaced) region.push_back(next);
            };
            if (x > 0u) enqueue(x - 1u, y);
            if (x + 1u < _state.cols) enqueue(x + 1u, y);
            if (y > 0u) enqueue(x, y - 1u);
            if (y + 1u < _state.rows) enqueue(x, y + 1u);
        }
    } catch (const std::bad_alloc&) {
        return 0u;
    }
    TilemapLayer& layer = _state.layers[_state.activeLayer];
    uint32_t changed = 0u;
    bool clearedTerrain = false;
    for (const size_t index : region) {
        const bool hadTerrain = layer.terrainIds[index] != 0u;
        if (layer.tiles[index] != tileId || hadTerrain) {
            layer.tiles[index] = tileId;
            layer.terrainIds[index] = 0u;
            clearedTerrain = clearedTerrain || hadTerrain;
            ++changed;
        }
    }
    if (clearedTerrain) changed += refreshTerrains(_state.activeLayer);
    _dirty = _dirty || changed > 0u;
    return changed;
}

uint32_t TilemapDocument::floodFillTerrain(uint32_t col, uint32_t row,
                                            uint32_t terrainId)
{
    if (col >= _state.cols || row >= _state.rows
        || terrainDefinition(terrainId) == nullptr) return 0u;
    TilemapLayer& layer = _state.layers[_state.activeLayer];
    const uint32_t sourceTerrain = terrainAt(col, row);
    if (sourceTerrain == terrainId) return 0u;
    const uint32_t sourceTile = tileAt(col, row);
    const size_t cellCount = static_cast<size_t>(_state.cols) * _state.rows;
    std::vector<uint8_t> visited;
    std::vector<size_t> region;
    try {
        visited.assign(cellCount, 0u);
        region.push_back(indexOf(col, row));
        visited[region.front()] = 1u;
        for (size_t cursor = 0u; cursor < region.size(); ++cursor) {
            const size_t index = region[cursor];
            const uint32_t x = static_cast<uint32_t>(index % _state.cols);
            const uint32_t y = static_cast<uint32_t>(index / _state.cols);
            const auto enqueue = [&](uint32_t nx, uint32_t ny) {
                const size_t next = indexOf(nx, ny);
                if (visited[next] != 0u) return;
                visited[next] = 1u;
                const uint32_t provenance = layer.terrainIds[next];
                if (sourceTerrain != 0u
                    ? provenance == sourceTerrain
                    : provenance == 0u && layer.tiles[next] == sourceTile) {
                    region.push_back(next);
                }
            };
            if (x > 0u) enqueue(x - 1u, y);
            if (x + 1u < _state.cols) enqueue(x + 1u, y);
            if (y > 0u) enqueue(x, y - 1u);
            if (y + 1u < _state.rows) enqueue(x, y + 1u);
        }
    } catch (const std::bad_alloc&) {
        return 0u;
    }
    for (const size_t index : region) {
        layer.terrainIds[index] = terrainId;
    }
    const uint32_t changed = static_cast<uint32_t>(region.size())
        + refreshTerrains(_state.activeLayer);
    _dirty = true;
    return changed;
}

uint8_t TilemapDocument::shadowMaskAt(uint32_t col,
                                      uint32_t row) const noexcept
{
    if (col >= _state.cols || row >= _state.rows) return ShadowMask_None;
    const size_t index = indexOf(col, row);
    return index < _state.shadowMasks.size()
        ? _state.shadowMasks[index] : ShadowMask_None;
}

bool TilemapDocument::paintShadow(uint32_t col, uint32_t row,
                                  uint8_t mask) noexcept
{
    if (col >= _state.cols || row >= _state.rows
        || (mask & ~ShadowMask_All) != 0u) return false;
    uint8_t& current = _state.shadowMasks[indexOf(col, row)];
    if (current == mask) return true;
    current = mask;
    _dirty = true;
    return true;
}

uint32_t TilemapDocument::paintShadowRect(
    uint32_t firstCol, uint32_t firstRow,
    uint32_t lastCol, uint32_t lastRow, uint8_t mask) noexcept
{
    if (_state.cols == 0u || _state.rows == 0u
        || (mask & ~ShadowMask_All) != 0u) return 0u;
    const uint32_t minCol = std::min(firstCol, lastCol);
    const uint32_t minRow = std::min(firstRow, lastRow);
    if (minCol >= _state.cols || minRow >= _state.rows) return 0u;
    const uint32_t maxCol = std::min(std::max(firstCol, lastCol),
                                     _state.cols - 1u);
    const uint32_t maxRow = std::min(std::max(firstRow, lastRow),
                                     _state.rows - 1u);
    if (_state.shadowMasks.size()
        != static_cast<size_t>(_state.cols) * _state.rows) return 0u;
    uint32_t changed = 0u;
    for (uint32_t row = minRow; row <= maxRow; ++row) {
        for (uint32_t col = minCol; col <= maxCol; ++col) {
            uint8_t& current = _state.shadowMasks[indexOf(col, row)];
            if (current != mask) {
                current = mask;
                ++changed;
            }
        }
    }
    _dirty = _dirty || changed > 0u;
    return changed;
}

uint32_t TilemapDocument::floodFillShadow(uint32_t col, uint32_t row,
                                          uint8_t mask)
{
    if (col >= _state.cols || row >= _state.rows
        || (mask & ~ShadowMask_All) != 0u) return 0u;
    const uint8_t source = shadowMaskAt(col, row);
    if (source == mask) return 0u;
    const size_t cellCount = static_cast<size_t>(_state.cols) * _state.rows;
    if (_state.shadowMasks.size() != cellCount) return 0u;
    std::vector<uint8_t> visited;
    std::vector<size_t> region;
    try {
        visited.assign(cellCount, 0u);
        region.push_back(indexOf(col, row));
        visited[region.front()] = 1u;
        for (size_t cursor = 0u; cursor < region.size(); ++cursor) {
            const size_t index = region[cursor];
            const uint32_t x = static_cast<uint32_t>(index % _state.cols);
            const uint32_t y = static_cast<uint32_t>(index / _state.cols);
            const auto enqueue = [&](uint32_t nx, uint32_t ny) {
                const size_t next = indexOf(nx, ny);
                if (visited[next] != 0u) return;
                visited[next] = 1u;
                if (_state.shadowMasks[next] == source) region.push_back(next);
            };
            if (x > 0u) enqueue(x - 1u, y);
            if (x + 1u < _state.cols) enqueue(x + 1u, y);
            if (y > 0u) enqueue(x, y - 1u);
            if (y + 1u < _state.rows) enqueue(x, y + 1u);
        }
    } catch (const std::bad_alloc&) {
        return 0u;
    }
    for (const size_t index : region) _state.shadowMasks[index] = mask;
    _dirty = true;
    return static_cast<uint32_t>(region.size());
}

bool TilemapDocument::setShadowColor(uint32_t rgba) noexcept
{
    if (_state.shadowColorRgba == rgba) return false;
    _state.shadowColorRgba = rgba;
    _dirty = true;
    return true;
}

bool TilemapDocument::setTerrainDefinition(TerrainDefinition definition)
{
    if (definition.terrainId == 0u) return false;
    if (definition.name.empty()) {
        definition.name = "Terrain " + std::to_string(definition.terrainId);
    }
    for (AutoTileRule& rule : definition.rules) {
        rule.neighborMask = static_cast<uint8_t>(
            rule.neighborMask & rule.matchMask);
    }
    const auto found = _state.terrains.find(definition.terrainId);
    const bool definitionChanged = found == _state.terrains.end()
        || found->second != definition;
    bool assetsChanged = ensureTileAsset(definition.fallbackTileId);
    for (const AutoTileRule& rule : definition.rules) {
        assetsChanged = ensureTileAsset(rule.tileId) || assetsChanged;
    }
    if (!definitionChanged && !assetsChanged) return false;
    const uint32_t terrainId = definition.terrainId;
    _state.terrains[terrainId] = std::move(definition);
    for (size_t layer = 0u; layer < _state.layers.size(); ++layer) {
        refreshTerrains(layer, terrainId);
    }
    _dirty = true;
    return true;
}

bool TilemapDocument::removeTerrainDefinition(uint32_t terrainId)
{
    if (terrainId == 0u || _state.terrains.erase(terrainId) == 0u) {
        return false;
    }
    for (TilemapLayer& layer : _state.layers) {
        for (uint32_t& cellTerrain : layer.terrainIds) {
            if (cellTerrain == terrainId) cellTerrain = 0u;
        }
    }
    for (auto& [stampId, stamp] : _state.tileStamps) {
        (void)stampId;
        for (TileStampCell& cell : stamp.cells) {
            if (cell.terrainId == terrainId) cell.terrainId = 0u;
        }
    }
    _dirty = true;
    return true;
}

const TerrainDefinition* TilemapDocument::terrainDefinition(
    uint32_t terrainId) const noexcept
{
    const auto found = _state.terrains.find(terrainId);
    return found == _state.terrains.end() ? nullptr : &found->second;
}

bool TilemapDocument::setCollisionFlags(uint32_t tileId, uint32_t flags)
{
    const uint32_t previous = collisionFlagsFor(tileId);
    if (previous == flags) {
        return false;
    }
    if (flags == 0u) {
        _state.collisionFlags.erase(tileId);
    } else {
        _state.collisionFlags[tileId] = flags;
    }
    _dirty = true;
    return true;
}

bool TilemapDocument::setAnimation(
    uint32_t sourceTileId, std::vector<TileAnimationFrame> frames)
{
    const auto it = _state.animations.find(sourceTileId);
    if (frames.empty()) {
        if (it == _state.animations.end()) {
            return false;
        }
        _state.animations.erase(it);
    } else {
        if (it != _state.animations.end() && it->second == frames) {
            return false;
        }
        _state.animations[sourceTileId] = std::move(frames);
    }
    _dirty = true;
    return true;
}

std::string TilemapDocument::normalizeAssetFolder(std::string path)
{
    std::replace(path.begin(), path.end(), '\\', '/');
    std::vector<std::string> parts;
    size_t start = 0u;
    while (start <= path.size()) {
        const size_t slash = path.find('/', start);
        const std::string part = path.substr(
            start, slash == std::string::npos ? std::string::npos
                                               : slash - start);
        if (!part.empty() && part != ".") {
            if (part == "..") {
                if (!parts.empty()) {
                    parts.pop_back();
                }
            } else {
                parts.push_back(part);
            }
        }
        if (slash == std::string::npos) {
            break;
        }
        start = slash + 1u;
    }
    if (parts.empty() || parts.front() != "Tiles") {
        parts.insert(parts.begin(), "Tiles");
    }
    std::string normalized;
    for (const std::string& part : parts) {
        if (!normalized.empty()) {
            normalized.push_back('/');
        }
        normalized += part;
    }
    return normalized;
}

bool TilemapDocument::assetFolderContains(
    const std::string& parent, const std::string& candidate) noexcept
{
    return candidate == parent
        || (candidate.size() > parent.size()
            && candidate.compare(0u, parent.size(), parent) == 0
            && candidate[parent.size()] == '/');
}

bool TilemapDocument::addAssetFolder(std::string path)
{
    path = normalizeAssetFolder(std::move(path));
    std::vector<std::string> missing;
    size_t slash = 0u;
    while (true) {
        slash = path.find('/', slash + 1u);
        const std::string parent = slash == std::string::npos
            ? path : path.substr(0u, slash);
        if (std::find(_state.assetFolders.begin(), _state.assetFolders.end(),
                      parent) == _state.assetFolders.end()) {
            missing.push_back(parent);
        }
        if (slash == std::string::npos) {
            break;
        }
    }
    if (_state.assetFolders.size() + missing.size() > kMaxAssetFolders) {
        return false;
    }
    _state.assetFolders.insert(_state.assetFolders.end(),
                               missing.begin(), missing.end());
    _dirty = _dirty || !missing.empty();
    return !missing.empty();
}

bool TilemapDocument::ensureTileAsset(uint32_t tileId, std::string name,
                                      std::string folder)
{
    const auto found = _state.tileAssets.find(tileId);
    if (found != _state.tileAssets.end()) {
        return false;
    }
    if (_state.tileAssets.size() >= kMaxTileAssets) return false;
    folder = normalizeAssetFolder(std::move(folder));
    addAssetFolder(folder);
    if (std::find(_state.assetFolders.begin(), _state.assetFolders.end(),
                  folder) == _state.assetFolders.end()) {
        return false;
    }
    if (name.empty()) {
        name = tileId == _state.defaultTileId
            ? "Empty" : "Tile " + std::to_string(tileId);
    }
    _state.tileAssets.emplace(tileId, TileAssetEntry{
        tileId, std::move(name), std::move(folder), 0u});
    _dirty = true;
    return true;
}

bool TilemapDocument::moveTileAsset(uint32_t tileId, std::string folder)
{
    folder = normalizeAssetFolder(std::move(folder));
    auto found = _state.tileAssets.find(tileId);
    if (found == _state.tileAssets.end() || found->second.folder == folder) {
        return false;
    }
    addAssetFolder(folder);
    if (std::find(_state.assetFolders.begin(), _state.assetFolders.end(),
                  folder) == _state.assetFolders.end()) {
        return false;
    }
    found->second.folder = std::move(folder);
    _dirty = true;
    return true;
}

bool TilemapDocument::renameTileAsset(uint32_t tileId, std::string name)
{
    auto found = _state.tileAssets.find(tileId);
    if (found == _state.tileAssets.end() || name.empty()
        || found->second.name == name) {
        return false;
    }
    found->second.name = std::move(name);
    _dirty = true;
    return true;
}

bool TilemapDocument::setTileAssetPreviewColor(uint32_t tileId, uint32_t rgba)
{
    auto found = _state.tileAssets.find(tileId);
    if (found == _state.tileAssets.end() || found->second.previewRgba == rgba) {
        return false;
    }
    found->second.previewRgba = rgba;
    _dirty = true;
    return true;
}

bool TilemapDocument::setTileAssetTint(uint32_t tileId, uint32_t rgba)
{
    auto found = _state.tileAssets.find(tileId);
    if (found == _state.tileAssets.end() || found->second.tintRgba == rgba) {
        return false;
    }
    found->second.tintRgba = rgba;
    _dirty = true;
    return true;
}

bool TilemapDocument::importTileAtlas(TileAtlasSource source,
                                      std::string folder,
                                      std::vector<AtlasTileImport> tiles)
{
    if (source.atlasId == 0u || source.name.empty()
        || source.sourcePath.empty() || !validAtlasSource(source)
        || tiles.empty()
        || _state.tileAtlases.size() >= kMaxAtlasSources
        || tiles.size() > kMaxTileAssets - std::min(
            _state.tileAssets.size(), kMaxTileAssets)
        || _state.tileAtlases.contains(source.atlasId)) {
        return false;
    }
    std::set<uint32_t> importedIds;
    for (const AtlasTileImport& tile : tiles) {
        const uint64_t right = static_cast<uint64_t>(tile.sourceX)
            + tile.sourceWidth;
        const uint64_t bottom = static_cast<uint64_t>(tile.sourceY)
            + tile.sourceHeight;
        if (tile.sourceWidth == 0u || tile.sourceHeight == 0u
            || right > source.imageWidth || bottom > source.imageHeight
            || _state.tileAssets.contains(tile.tileId)
            || !importedIds.insert(tile.tileId).second) {
            return false;
        }
    }

    folder = normalizeAssetFolder(std::move(folder));
    addAssetFolder(folder);
    if (std::find(_state.assetFolders.begin(), _state.assetFolders.end(),
                  folder) == _state.assetFolders.end()) {
        return false;
    }
    const uint32_t atlasId = source.atlasId;
    _state.tileAtlases.emplace(atlasId, std::move(source));
    for (AtlasTileImport& tile : tiles) {
        if (tile.name.empty()) {
            tile.name = "Tile " + std::to_string(tile.tileId);
        }
        TileAssetEntry entry;
        entry.tileId = tile.tileId;
        entry.name = std::move(tile.name);
        entry.folder = folder;
        entry.previewRgba = tile.previewRgba;
        entry.atlasId = atlasId;
        entry.sourceX = tile.sourceX;
        entry.sourceY = tile.sourceY;
        entry.sourceWidth = tile.sourceWidth;
        entry.sourceHeight = tile.sourceHeight;
        _state.tileAssets.emplace(entry.tileId, std::move(entry));
    }
    _dirty = true;
    return true;
}

bool TilemapDocument::relinkTileAtlasSources(
    const std::map<uint32_t, std::string>& sourcePaths)
{
    if (sourcePaths.empty()) return false;
    bool changed = false;
    for (const auto& [atlasId, sourcePath] : sourcePaths) {
        const auto found = _state.tileAtlases.find(atlasId);
        if (found == _state.tileAtlases.end() || sourcePath.empty()) {
            return false;
        }
        changed = changed || found->second.sourcePath != sourcePath;
    }
    if (!changed) return false;
    for (const auto& [atlasId, sourcePath] : sourcePaths) {
        _state.tileAtlases.at(atlasId).sourcePath = sourcePath;
    }
    _dirty = true;
    return true;
}

const TileAssetEntry* TilemapDocument::tileAsset(uint32_t tileId) const noexcept
{
    const auto found = _state.tileAssets.find(tileId);
    return found == _state.tileAssets.end() ? nullptr : &found->second;
}

const TileAtlasSource* TilemapDocument::tileAtlas(
    uint32_t atlasId) const noexcept
{
    const auto found = _state.tileAtlases.find(atlasId);
    return found == _state.tileAtlases.end() ? nullptr : &found->second;
}

bool TilemapDocument::setTileStamp(TileStampDefinition definition)
{
    if (definition.stampId == 0u || definition.name.empty()
        || definition.cells.empty()
        || definition.cells.size() > kMaxStampCells) return false;
    const bool replacing = _state.tileStamps.contains(definition.stampId);
    if (!replacing && _state.tileStamps.size() >= kMaxTileStamps) return false;
    std::set<std::pair<int32_t, int32_t>> offsets;
    for (const TileStampCell& cell : definition.cells) {
        if (cell.offsetCol < -kMaxStampOffset
            || cell.offsetCol > kMaxStampOffset
            || cell.offsetRow < -kMaxStampOffset
            || cell.offsetRow > kMaxStampOffset
            || (cell.tileId != _state.defaultTileId
                && !_state.tileAssets.contains(cell.tileId))
            || (cell.terrainId != 0u
                && !_state.terrains.contains(cell.terrainId))
            || (cell.shadowMask
                && (*cell.shadowMask & ~ShadowMask_All) != 0u)
            || !offsets.emplace(cell.offsetCol, cell.offsetRow).second) {
            return false;
        }
    }
    const auto found = _state.tileStamps.find(definition.stampId);
    if (found != _state.tileStamps.end() && found->second == definition) {
        return false;
    }
    _state.tileStamps[definition.stampId] = std::move(definition);
    _dirty = true;
    return true;
}

uint32_t TilemapDocument::paintStamp(uint32_t firstCol, uint32_t firstRow,
                                     uint32_t stampId) noexcept
{
    const TileStampDefinition* stamp = tileStamp(stampId);
    if (stamp == nullptr || _state.cols == 0u || _state.rows == 0u) return 0u;
    TilemapLayer& layer = _state.layers[_state.activeLayer];
    uint32_t changed = 0u;
    bool terrainOrTileChanged = false;
    for (const TileStampCell& cell : stamp->cells) {
        const int64_t col = static_cast<int64_t>(firstCol) + cell.offsetCol;
        const int64_t row = static_cast<int64_t>(firstRow) + cell.offsetRow;
        if (col < 0 || row < 0 || col >= _state.cols || row >= _state.rows)
            continue;
        const size_t index = indexOf(static_cast<uint32_t>(col),
                                     static_cast<uint32_t>(row));
        bool cellChanged = false;
        if (cell.terrainId != 0u) {
            if (layer.terrainIds[index] != cell.terrainId) {
                layer.terrainIds[index] = cell.terrainId;
                cellChanged = terrainOrTileChanged = true;
            }
        } else {
            if (layer.tiles[index] != cell.tileId
                || layer.terrainIds[index] != 0u) {
                layer.tiles[index] = cell.tileId;
                layer.terrainIds[index] = 0u;
                cellChanged = terrainOrTileChanged = true;
            }
        }
        if (cell.shadowMask
            && _state.shadowMasks[index] != *cell.shadowMask) {
            _state.shadowMasks[index] = *cell.shadowMask;
            cellChanged = true;
        }
        if (cellChanged) ++changed;
    }
    if (changed > 0u) {
        if (terrainOrTileChanged) changed += refreshTerrains(_state.activeLayer);
        _dirty = true;
    }
    return changed;
}

bool TilemapDocument::removeTileStamp(uint32_t stampId)
{
    if (_state.tileStamps.erase(stampId) == 0u) return false;
    _dirty = true;
    return true;
}

const TileStampDefinition* TilemapDocument::tileStamp(
    uint32_t stampId) const noexcept
{
    const auto found = _state.tileStamps.find(stampId);
    return found == _state.tileStamps.end() ? nullptr : &found->second;
}

uint32_t TilemapDocument::collisionFlagsFor(uint32_t tileId) const noexcept
{
    const auto it = _state.collisionFlags.find(tileId);
    return it == _state.collisionFlags.end() ? 0u : it->second;
}

void TilemapDocument::restore(const Snapshot& snapshot, bool dirty)
{
    _state = snapshot;
    _state.activeLayer = std::min(_state.activeLayer,
        _state.layers.empty() ? 0u : _state.layers.size() - 1u);
    _dirty = dirty;
}

bool TilemapDocument::load(const std::string& path, std::string* error)
{
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
    if (!file) {
        setError(error, "Could not open tilemap document.");
        return false;
    }
    const std::string source(std::istreambuf_iterator<char>{file}, {});
    if (file.bad()) {
        setError(error, "Could not read tilemap document.");
        return false;
    }
    try {
        const nlohmann::json root = nlohmann::json::parse(source);
        TilemapDocument loaded;
        // Keep legacy oversized maps readable so their grid can be repaired.
        if (!loaded.initialize(root.at("cols").get<uint32_t>(),
                               root.at("rows").get<uint32_t>(),
                               root.at("tileWidth").get<uint32_t>(),
                               root.at("tileHeight").get<uint32_t>(),
                               root.value("defaultTileId", 0u))) {
            setError(error, "Tilemap dimensions are invalid.");
            return false;
        }
        const size_t cellCount = static_cast<size_t>(loaded._state.cols)
            * loaded._state.rows;
        auto readCells = [&](const nlohmann::json& values,
                             std::vector<uint32_t>& destination,
                             uint32_t fill) {
            if (!values.is_array() || values.size() > cellCount) {
                return false;
            }
            destination.assign(cellCount, fill);
            for (size_t i = 0; i < values.size(); ++i) {
                destination[i] = values[i].get<uint32_t>();
            }
            return true;
        };
        if (root.contains("layers")) {
            const auto& layers = root.at("layers");
            if (!layers.is_array() || layers.empty()) {
                setError(error, "Tilemap layers must be a non-empty array.");
                return false;
            }
            if (layers.size() > kMaxLayerCount
                || static_cast<uint64_t>(cellCount) * layers.size()
                    > kMaxStoredLayerCells) {
                setError(error, "Tilemap layer storage exceeds the editor budget.");
                return false;
            }
            loaded._state.layers.clear();
            for (size_t i = 0u; i < layers.size(); ++i) {
                const auto& layerJson = layers[i];
                TilemapLayer layer;
                layer.name = layerJson.value(
                    "name", "Layer " + std::to_string(i + 1u));
                layer.visible = layerJson.value("visible", true);
                if (!readCells(layerJson.value(
                        "tiles", nlohmann::json::array()), layer.tiles,
                        loaded._state.defaultTileId)) {
                    setError(error, "A layer tile array exceeds the grid.");
                    return false;
                }
                if (!readCells(layerJson.value(
                        "terrainIds", nlohmann::json::array()),
                        layer.terrainIds, 0u)) {
                    setError(error, "A layer terrain array exceeds the grid.");
                    return false;
                }
                loaded._state.layers.push_back(std::move(layer));
            }
        } else if (root.contains("tiles")) {
            if (!readCells(root.at("tiles"),
                           loaded._state.layers.front().tiles,
                           loaded._state.defaultTileId)) {
                setError(error, "Tile array exceeds the declared grid.");
                return false;
            }
        }
        loaded._state.activeLayer = std::min(
            root.value("editorActiveLayer", size_t{0}),
            loaded._state.layers.size() - 1u);

        if (root.contains("shadows")) {
            const nlohmann::json& shadowsJson = root.at("shadows");
            if (!shadowsJson.is_object()
                || !shadowsJson.contains("masks")
                || !shadowsJson.at("masks").is_array()
                || shadowsJson.at("masks").size() != cellCount) {
                setError(error, "Tilemap shadow masks must match the grid.");
                return false;
            }
            loaded._state.shadowColorRgba = shadowsJson.value(
                "colorRgba", 0x00000080u);
            loaded._state.shadowMasks.clear();
            loaded._state.shadowMasks.reserve(cellCount);
            for (const auto& maskJson : shadowsJson.at("masks")) {
                const uint32_t mask = maskJson.get<uint32_t>();
                if (mask > ShadowMask_All) {
                    setError(error, "A Tilemap shadow mask has invalid bits.");
                    return false;
                }
                loaded._state.shadowMasks.push_back(
                    static_cast<uint8_t>(mask));
            }
        }

        nlohmann::json pendingStamps = nlohmann::json::array();
        if (root.contains("tileAssets") && root.at("tileAssets").is_object()) {
            const auto& assetsJson = root.at("tileAssets");
            const nlohmann::json foldersJson = assetsJson.value(
                "folders", nlohmann::json::array());
            const nlohmann::json atlasesJson = assetsJson.value(
                "atlases", nlohmann::json::array());
            const nlohmann::json entriesJson = assetsJson.value(
                "entries", nlohmann::json::array());
            pendingStamps = assetsJson.value(
                "stamps", nlohmann::json::array());
            if (!foldersJson.is_array() || !atlasesJson.is_array()
                || !entriesJson.is_array() || !pendingStamps.is_array()
                || foldersJson.size() > kMaxAssetFolders
                || atlasesJson.size() > kMaxAtlasSources
                || entriesJson.size() > kMaxTileAssets
                || pendingStamps.size() > kMaxTileStamps) {
                setError(error, "Tile asset metadata exceeds the editor budget.");
                return false;
            }
            loaded._state.assetFolders.clear();
            loaded._state.tileAssets.clear();
            loaded._state.tileAtlases.clear();
            for (const auto& folder : foldersJson) {
                loaded.addAssetFolder(folder.get<std::string>());
            }
            for (const auto& atlasJson : atlasesJson) {
                TileAtlasSource atlas;
                atlas.atlasId = atlasJson.value("atlasId", 0u);
                atlas.name = atlasJson.value("name", std::string{});
                atlas.sourcePath = atlasJson.value(
                    "sourcePath", std::string{});
                atlas.imageWidth = atlasJson.value("imageWidth", 0u);
                atlas.imageHeight = atlasJson.value("imageHeight", 0u);
                atlas.tileWidth = atlasJson.value("tileWidth", 0u);
                atlas.tileHeight = atlasJson.value("tileHeight", 0u);
                atlas.marginX = atlasJson.value("marginX", 0u);
                atlas.marginY = atlasJson.value("marginY", 0u);
                atlas.spacingX = atlasJson.value("spacingX", 0u);
                atlas.spacingY = atlasJson.value("spacingY", 0u);
                atlas.columns = atlasJson.value("columns", 0u);
                atlas.rows = atlasJson.value("rows", 0u);
                atlas.layout = atlasJson.value("layout", std::string("grid"))
                    == "regions" ? TileAtlasLayout::Regions
                                  : TileAtlasLayout::Grid;
                if (static_cast<uint64_t>(atlas.columns) * atlas.rows
                    > kMaxAtlasCells) {
                    setError(error, "A tile atlas grid exceeds the editor budget.");
                    return false;
                }
                if (atlas.atlasId == 0u || atlas.name.empty()
                    || atlas.sourcePath.empty() || !validAtlasSource(atlas)
                    || loaded._state.tileAtlases.contains(atlas.atlasId)) {
                    setError(error, "A tile atlas exceeds the editor budget or is invalid.");
                    return false;
                }
                loaded._state.tileAtlases[atlas.atlasId] = std::move(atlas);
            }
            for (const auto& entry : entriesJson) {
                const uint32_t tileId = entry.at("tileId").get<uint32_t>();
                const std::string folder = loaded.normalizeAssetFolder(
                    entry.value("folder", std::string("Tiles")));
                loaded.addAssetFolder(folder);
                TileAssetEntry asset;
                asset.tileId = tileId;
                asset.name = entry.value(
                    "name", "Tile " + std::to_string(tileId));
                asset.folder = folder;
                asset.previewRgba = entry.value("previewRgba", 0u);
                asset.tintRgba = entry.value("tintRgba", 0xffffffffu);
                asset.atlasId = entry.value("atlasId", 0u);
                const auto sourceRect = entry.value(
                    "sourceRect", nlohmann::json::array());
                if (sourceRect.is_array() && sourceRect.size() == 4u) {
                    asset.sourceX = sourceRect[0].get<uint32_t>();
                    asset.sourceY = sourceRect[1].get<uint32_t>();
                    asset.sourceWidth = sourceRect[2].get<uint32_t>();
                    asset.sourceHeight = sourceRect[3].get<uint32_t>();
                }
                const TileAtlasSource* atlas = loaded.tileAtlas(asset.atlasId);
                const uint64_t right = static_cast<uint64_t>(asset.sourceX)
                    + asset.sourceWidth;
                const uint64_t bottom = static_cast<uint64_t>(asset.sourceY)
                    + asset.sourceHeight;
                if (atlas == nullptr || asset.sourceWidth == 0u
                    || asset.sourceHeight == 0u
                    || right > atlas->imageWidth
                    || bottom > atlas->imageHeight) {
                    asset.atlasId = 0u;
                    asset.sourceX = asset.sourceY = 0u;
                    asset.sourceWidth = asset.sourceHeight = 0u;
                }
                loaded._state.tileAssets[tileId] = std::move(asset);
            }
        }
        for (const auto& terrainJson : root.value(
                 "terrains", nlohmann::json::array())) {
            TerrainDefinition definition;
            definition.terrainId = terrainJson.value("terrainId", 0u);
            if (definition.terrainId == 0u) continue;
            definition.name = terrainJson.value(
                "name", "Terrain " + std::to_string(definition.terrainId));
            definition.fallbackTileId = terrainJson.value(
                "fallbackTileId", loaded._state.defaultTileId);
            for (const auto& ruleJson : terrainJson.value(
                     "rules", nlohmann::json::array())) {
                AutoTileRule rule;
                rule.matchMask = static_cast<uint8_t>(
                    ruleJson.value("matchMask", 0xffu) & 0xffu);
                rule.neighborMask = static_cast<uint8_t>(
                    ruleJson.value("neighborMask", 0u) & rule.matchMask);
                rule.tileId = ruleJson.value(
                    "tileId", definition.fallbackTileId);
                definition.rules.push_back(rule);
            }
            loaded._state.terrains[definition.terrainId] =
                std::move(definition);
        }
        for (TilemapLayer& layer : loaded._state.layers) {
            for (uint32_t& terrainId : layer.terrainIds) {
                if (terrainId != 0u
                    && !loaded._state.terrains.contains(terrainId)) {
                    terrainId = 0u;
                }
            }
        }
        loaded.addAssetFolder("Tiles");
        for (const TilemapLayer& layer : loaded._state.layers) {
            for (uint32_t tileId : layer.tiles) {
                loaded.ensureTileAsset(tileId);
            }
        }
        for (const auto& [terrainId, definition] : loaded._state.terrains) {
            (void)terrainId;
            loaded.ensureTileAsset(definition.fallbackTileId);
            for (const AutoTileRule& rule : definition.rules) {
                loaded.ensureTileAsset(rule.tileId);
            }
        }
        for (const auto& stampJson : pendingStamps) {
            TileStampDefinition stamp;
            stamp.stampId = stampJson.value("stampId", 0u);
            stamp.name = stampJson.value("name", std::string{});
            const nlohmann::json cellsJson = stampJson.value(
                "cells", nlohmann::json::array());
            if (!cellsJson.is_array() || cellsJson.size() > kMaxStampCells) {
                setError(error, "A tile Stamp exceeds the editor budget.");
                return false;
            }
            for (const auto& cellJson : cellsJson) {
                const uint32_t shadowMask = cellJson.value("shadowMask", 0u);
                if (cellJson.contains("shadowMask")
                    && shadowMask > ShadowMask_All) {
                    setError(error, "A tile Stamp has an invalid shadow mask.");
                    return false;
                }
                stamp.cells.push_back({
                    cellJson.value("offsetCol", 0),
                    cellJson.value("offsetRow", 0),
                    cellJson.value("tileId", 0u),
                    cellJson.value("terrainId", 0u),
                    cellJson.contains("shadowMask")
                        ? std::optional<uint8_t>{static_cast<uint8_t>(shadowMask)}
                        : std::nullopt});
            }
            if (!loaded.setTileStamp(std::move(stamp))) {
                setError(error, "A tile Stamp is invalid.");
                return false;
            }
        }
        for (const auto& entry : root.value(
                 "collisionFlags", nlohmann::json::array())) {
            loaded._state.collisionFlags[
                entry.at("tileId").get<uint32_t>()]
                = entry.at("flags").get<uint32_t>();
        }
        for (const auto& entry : root.value(
                 "animations", nlohmann::json::array())) {
            std::vector<TileAnimationFrame> frames;
            for (const auto& frame : entry.at("frames")) {
                frames.push_back({frame.at("tileId").get<uint32_t>(),
                                  frame.at("durationMs").get<uint32_t>()});
            }
            if (!frames.empty()) {
                loaded._state.animations[
                    entry.at("sourceTileId").get<uint32_t>()]
                    = std::move(frames);
            }
        }
        loaded._path = path;
        loaded._dirty = false;
        *this = std::move(loaded);
        if (error != nullptr) {
            error->clear();
        }
        return true;
    } catch (const std::exception& ex) {
        setError(error, ex.what());
        return false;
    }
}

bool TilemapDocument::save(const std::string& path, std::string* error)
{
    const std::string destination = path.empty() ? _path : path;
    if (destination.empty() || _state.cols == 0u || _state.rows == 0u) {
        setError(error, "Tilemap document has no destination or grid.");
        return false;
    }
    if (!validRuntimeTileSize(_state.tileWidth, _state.tileHeight)) {
        setError(error, "Tile width and height must be between 1 and 65535 pixels for runtime assets.");
        return false;
    }
    nlohmann::json root;
    root["name"] = documentName(destination);
    root["cols"] = _state.cols;
    root["rows"] = _state.rows;
    root["tileWidth"] = _state.tileWidth;
    root["tileHeight"] = _state.tileHeight;
    root["defaultTileId"] = _state.defaultTileId;
    root["mode"] = "wide32";
    // Legacy single-layer readers keep seeing the bottom layer. Layer-aware
    // authoring uses the explicit array below.
    root["tiles"] = _state.layers.front().tiles;
    root["layers"] = nlohmann::json::array();
    for (const TilemapLayer& layer : _state.layers) {
        nlohmann::json layerJson = {
            {"name", layer.name},
            {"visible", layer.visible},
            {"tiles", layer.tiles}};
        if (std::any_of(layer.terrainIds.begin(), layer.terrainIds.end(),
                        [](uint32_t terrainId) { return terrainId != 0u; })) {
            layerJson["terrainIds"] = layer.terrainIds;
        }
        root["layers"].push_back(std::move(layerJson));
    }
    root["editorActiveLayer"] = _state.activeLayer;
    root["shadows"] = {
        {"colorRgba", _state.shadowColorRgba},
        {"masks", _state.shadowMasks}};
    root["tileAssets"] = {
        {"folders", _state.assetFolders},
        {"atlases", nlohmann::json::array()},
        {"entries", nlohmann::json::array()},
        {"stamps", nlohmann::json::array()}};
    for (const auto& [atlasId, atlas] : _state.tileAtlases) {
        root["tileAssets"]["atlases"].push_back({
            {"atlasId", atlasId},
            {"name", atlas.name},
            {"sourcePath", atlas.sourcePath},
            {"imageWidth", atlas.imageWidth},
            {"imageHeight", atlas.imageHeight},
            {"tileWidth", atlas.tileWidth},
            {"tileHeight", atlas.tileHeight},
            {"marginX", atlas.marginX},
            {"marginY", atlas.marginY},
            {"spacingX", atlas.spacingX},
            {"spacingY", atlas.spacingY},
            {"columns", atlas.columns},
            {"rows", atlas.rows},
            {"layout", atlas.layout == TileAtlasLayout::Regions
                ? "regions" : "grid"}});
    }
    for (const auto& [tileId, entry] : _state.tileAssets) {
        nlohmann::json assetJson = {
            {"tileId", tileId},
            {"name", entry.name},
            {"folder", entry.folder},
            {"previewRgba", entry.previewRgba},
            {"tintRgba", entry.tintRgba}};
        if (entry.atlasId != 0u) {
            assetJson["atlasId"] = entry.atlasId;
            assetJson["sourceRect"] = {
                entry.sourceX, entry.sourceY,
                entry.sourceWidth, entry.sourceHeight};
        }
        root["tileAssets"]["entries"].push_back(std::move(assetJson));
    }
    for (const auto& [stampId, stamp] : _state.tileStamps) {
        nlohmann::json stampJson = {
            {"stampId", stampId},
            {"name", stamp.name},
            {"cells", nlohmann::json::array()}};
        for (const TileStampCell& cell : stamp.cells) {
            nlohmann::json cellJson = {
                {"offsetCol", cell.offsetCol},
                {"offsetRow", cell.offsetRow},
                {"tileId", cell.tileId}};
            if (cell.terrainId != 0u) cellJson["terrainId"] = cell.terrainId;
            if (cell.shadowMask) {
                cellJson["shadowMask"] = *cell.shadowMask;
            }
            stampJson["cells"].push_back(std::move(cellJson));
        }
        root["tileAssets"]["stamps"].push_back(std::move(stampJson));
    }
    root["terrains"] = nlohmann::json::array();
    for (const auto& [terrainId, definition] : _state.terrains) {
        nlohmann::json terrainJson = {
            {"terrainId", terrainId},
            {"name", definition.name},
            {"fallbackTileId", definition.fallbackTileId},
            {"rules", nlohmann::json::array()}};
        for (const AutoTileRule& rule : definition.rules) {
            terrainJson["rules"].push_back({
                {"matchMask", rule.matchMask},
                {"neighborMask", rule.neighborMask},
                {"tileId", rule.tileId}});
        }
        root["terrains"].push_back(std::move(terrainJson));
    }
    root["collisionFlags"] = nlohmann::json::array();
    for (const auto& [tileId, flags] : _state.collisionFlags) {
        root["collisionFlags"].push_back(
            {{"tileId", tileId}, {"flags", flags}});
    }
    root["animations"] = nlohmann::json::array();
    for (const auto& [sourceTileId, frames] : _state.animations) {
        nlohmann::json entry;
        entry["sourceTileId"] = sourceTileId;
        entry["frames"] = nlohmann::json::array();
        for (const TileAnimationFrame& frame : frames) {
            entry["frames"].push_back(
                {{"tileId", frame.tileId}, {"durationMs", frame.durationMs}});
        }
        root["animations"].push_back(std::move(entry));
    }
    const std::string serialized = root.dump(2) + "\n";
    if (!ayt::io::File::atomicWriteUtf8(destination, serialized.data(),
                                    serialized.size())) {
        setError(error, "Atomic tilemap save failed.");
        return false;
    }
    _path = destination;
    _dirty = false;
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

} // namespace ayt::ay2d::editor

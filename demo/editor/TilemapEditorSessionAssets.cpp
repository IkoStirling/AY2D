#include "TilemapEditorSession.h"

#include "TileAtlasImportPreview.h"
#include "TileAtlasPicker.h"
#include "TilemapVisuals.h"

#include <AYUI/Button.h>
#include <AYUI/ColorPicker.h>
#include <AYUI/Modal.h>
#include <AYUI/Panel.h>
#include <AYUI/TextInput.h>
#include <AYUI/TextLabel.h>
#include <AYUI/TileView.h>
#include <AYUI/TreeView.h>

#include <algorithm>
#include <codecvt>
#include <cwctype>
#include <filesystem>
#include <functional>
#include <limits>
#include <locale>
#include <sstream>
#include <unordered_map>

namespace ayt::ay2d::editor {
namespace {

std::wstring fromUtf8(const std::string& text)
{
    try {
        return std::wstring_convert<std::codecvt_utf8<wchar_t>>{}.from_bytes(text);
    } catch (...) {
        return {text.begin(), text.end()};
    }
}

std::string toUtf8(const std::wstring& text)
{
    try {
        return std::wstring_convert<std::codecvt_utf8<wchar_t>>{}.to_bytes(text);
    } catch (...) {
        std::string fallback;
        fallback.reserve(text.size());
        for (wchar_t character : text) {
            fallback.push_back(character >= 0 && character <= 0x7f
                ? static_cast<char>(character) : '?');
        }
        return fallback;
    }
}

std::wstring lowerText(std::wstring text)
{
    std::transform(text.begin(), text.end(), text.begin(),
        [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
    return text;
}

bool atlasCellHasPixels(const AtlasImageData& image,
                        uint32_t x, uint32_t y,
                        uint32_t width, uint32_t height)
{
    if (image.bgraPixels.size()
        != static_cast<size_t>(image.width) * image.height * 4u) {
        return true;
    }
    for (uint32_t row = y; row < y + height; ++row) {
        for (uint32_t col = x; col < x + width; ++col) {
            const size_t pixel = (static_cast<size_t>(row) * image.width
                                  + col) * 4u;
            if (image.bgraPixels[pixel + 3u] != 0u) return true;
        }
    }
    return false;
}

uint32_t atlasCellAverageColor(const AtlasImageData& image,
                               uint32_t x, uint32_t y,
                               uint32_t width, uint32_t height)
{
    if (image.bgraPixels.size()
        != static_cast<size_t>(image.width) * image.height * 4u) {
        return 0u;
    }
    uint64_t red = 0u;
    uint64_t green = 0u;
    uint64_t blue = 0u;
    uint64_t weight = 0u;
    for (uint32_t row = y; row < y + height; ++row) {
        for (uint32_t col = x; col < x + width; ++col) {
            const size_t pixel = (static_cast<size_t>(row) * image.width
                                  + col) * 4u;
            const uint32_t alpha = image.bgraPixels[pixel + 3u];
            red += static_cast<uint64_t>(image.bgraPixels[pixel + 2u])
                * alpha;
            green += static_cast<uint64_t>(image.bgraPixels[pixel + 1u])
                * alpha;
            blue += static_cast<uint64_t>(image.bgraPixels[pixel + 0u])
                * alpha;
            weight += alpha;
        }
    }
    if (weight == 0u) return 0u;
    const uint32_t r = static_cast<uint32_t>(red / weight);
    const uint32_t g = static_cast<uint32_t>(green / weight);
    const uint32_t b = static_cast<uint32_t>(blue / weight);
    return (r << 24u) | (g << 16u) | (b << 8u) | 0xffu;
}

uint32_t suggestedTileSize(uint32_t width, uint32_t height,
                           uint32_t preferred)
{
    // Pixel-art sheets most commonly use a 16px base grid. It is only a
    // proposal: the import fields remain editable before any data changes.
    constexpr uint32_t candidates[] = {16u, 32u, 24u, 48u, 64u, 8u};
    for (uint32_t candidate : candidates) {
        if (width >= candidate && height >= candidate
            && width % candidate == 0u && height % candidate == 0u) {
            return candidate;
        }
    }
    if (preferred != 0u && width % preferred == 0u
        && height % preferred == 0u) {
        return preferred;
    }
    return std::max(1u, std::min({width, height, 16u}));
}

std::string pathPartUtf8(const std::filesystem::path& path)
{
    const auto encoded = path.generic_u8string();
    return {encoded.begin(), encoded.end()};
}

} // namespace

void TilemapEditorSession::rebuildAssetFolderMapping()
{
    _assetFolderFlatPaths.clear();
    std::unordered_map<std::string, int> indexByPath;
    for (size_t i = 0u; i < _assetFolderSourcePaths.size(); ++i) {
        indexByPath.emplace(_assetFolderSourcePaths[i], static_cast<int>(i));
    }
    std::vector<std::vector<int>> children(_assetFolderSourcePaths.size());
    std::vector<int> roots;
    for (size_t i = 0u; i < _assetFolderSourcePaths.size(); ++i) {
        const std::string& path = _assetFolderSourcePaths[i];
        const size_t slash = path.find_last_of('/');
        const auto parent = slash == std::string::npos
            ? indexByPath.end() : indexByPath.find(path.substr(0u, slash));
        if (parent == indexByPath.end()) {
            roots.push_back(static_cast<int>(i));
        } else {
            children[parent->second].push_back(static_cast<int>(i));
        }
    }
    std::function<void(int)> visit = [&](int index) {
        _assetFolderFlatPaths.push_back(_assetFolderSourcePaths[index]);
        if (index < static_cast<int>(_assetFolderExpanded.size())
            && _assetFolderExpanded[index]) {
            for (int child : children[index]) {
                visit(child);
            }
        }
    };
    for (int root : roots) {
        visit(root);
    }
}

void TilemapEditorSession::refreshAssetBrowser()
{
    if (_assetTree == nullptr || _palette == nullptr) {
        return;
    }
    std::unordered_map<std::string, bool> previousExpanded;
    for (size_t i = 0u; i < _assetFolderSourcePaths.size(); ++i) {
        previousExpanded[_assetFolderSourcePaths[i]] =
            i < _assetFolderExpanded.size() ? _assetFolderExpanded[i] : true;
    }

    _assetFolderSourcePaths = _model.document().assetFolders();
    _assetFolderExpanded.clear();
    _assetFolderExpanded.reserve(_assetFolderSourcePaths.size());
    std::unordered_map<std::string, int> indexByPath;
    for (size_t i = 0u; i < _assetFolderSourcePaths.size(); ++i) {
        indexByPath.emplace(_assetFolderSourcePaths[i], static_cast<int>(i));
        const auto old = previousExpanded.find(_assetFolderSourcePaths[i]);
        _assetFolderExpanded.push_back(
            old == previousExpanded.end() ? true : old->second);
    }

    std::vector<int> parentIndices(_assetFolderSourcePaths.size(), -1);
    std::vector<bool> hasChildren(_assetFolderSourcePaths.size(), false);
    for (size_t i = 0u; i < _assetFolderSourcePaths.size(); ++i) {
        const std::string& path = _assetFolderSourcePaths[i];
        const size_t slash = path.find_last_of('/');
        if (slash == std::string::npos) {
            continue;
        }
        const auto parent = indexByPath.find(path.substr(0u, slash));
        if (parent != indexByPath.end()) {
            parentIndices[i] = parent->second;
            hasChildren[parent->second] = true;
        }
    }

    std::vector<ayt::ui::TreeNodeData> nodes;
    nodes.reserve(_assetFolderSourcePaths.size());
    for (size_t i = 0u; i < _assetFolderSourcePaths.size(); ++i) {
        const std::string& path = _assetFolderSourcePaths[i];
        const size_t slash = path.find_last_of('/');
        ayt::ui::TreeNodeData node;
        size_t visibleAssetCount = 0u;
        for (const auto& [tileId, asset] :
             _model.document().tileAssets()) {
            (void)tileId;
            if (TilemapDocument::assetFolderContains(path, asset.folder)) {
                ++visibleAssetCount;
            }
        }
        node.label = fromUtf8(slash == std::string::npos
            ? path : path.substr(slash + 1u))
            + L"  (" + std::to_wstring(visibleAssetCount) + L")";
        node.hasChildren = hasChildren[i];
        node.expanded = _assetFolderExpanded[i];
        node.parentIndex = parentIndices[i];
        nodes.push_back(std::move(node));
    }

    if (indexByPath.find(_currentAssetFolder) == indexByPath.end()) {
        _currentAssetFolder = "Tiles";
    }
    _updatingAssetBrowser = true;
    _assetTree->setTree(nodes);
    rebuildAssetFolderMapping();
    const auto selected = std::find(_assetFolderFlatPaths.begin(),
                                    _assetFolderFlatPaths.end(),
                                    _currentAssetFolder);
    _assetTree->setSelectedIndex(selected == _assetFolderFlatPaths.end()
        ? -1 : static_cast<int>(std::distance(
            _assetFolderFlatPaths.begin(), selected)));
    _updatingAssetBrowser = false;
    refreshAssetList();
}

void TilemapEditorSession::refreshAssetList()
{
    if (_palette == nullptr) {
        return;
    }
    std::wstring query;
    if (auto* input = dynamic_cast<ayt::ui::TextInput*>(
            _ui->findById("asset_search"))) {
        query = lowerText(input->getText());
    }

    _visibleTileIds.clear();
    std::vector<std::wstring> labels;
    for (const auto& [tileId, asset] : _model.document().tileAssets()) {
        if (!TilemapDocument::assetFolderContains(
                _currentAssetFolder, asset.folder)) {
            continue;
        }
        const std::wstring label = fromUtf8(asset.name);
        if (!query.empty()
            && lowerText(label).find(query) == std::wstring::npos
            && std::to_wstring(tileId).find(query) == std::wstring::npos) {
            continue;
        }
        _visibleTileIds.push_back(tileId);
        labels.push_back(label);
    }

    _updatingAssetBrowser = true;
    _palette->setItems(labels);
    const auto selected = std::find(_visibleTileIds.begin(),
                                    _visibleTileIds.end(),
                                    _model.selectedTileId());
    _palette->setSelectedIndex(selected == _visibleTileIds.end()
        ? -1 : static_cast<int>(std::distance(
            _visibleTileIds.begin(), selected)));
    _updatingAssetBrowser = false;
    refreshPalettePresentation();
    if (auto* label = dynamic_cast<ayt::ui::TextLabel*>(
            _ui->findById("lbl_asset_path"))) {
        label->setText(fromUtf8(_currentAssetFolder)
            + L"  ·  includes subfolders");
    }
    syncAtlasPicker();
}

void TilemapEditorSession::syncAtlasPicker()
{
    if (_atlasPicker == nullptr || _ui == nullptr) return;

    uint32_t atlasId = 0u;
    const TileAssetEntry* selected = _model.document().tileAsset(
        _model.selectedTileId());
    if (selected != nullptr
        && TilemapDocument::assetFolderContains(
            _currentAssetFolder, selected->folder)) {
        atlasId = selected->atlasId;
    }
    if (atlasId == 0u) {
        for (const auto& [tileId, asset] : _model.document().tileAssets()) {
            (void)tileId;
            if (TilemapDocument::assetFolderContains(
                    _currentAssetFolder, asset.folder)
                && asset.atlasId != 0u) {
                atlasId = asset.atlasId;
                break;
            }
        }
    }

    const TileAtlasSource* source = _model.document().tileAtlas(atlasId);
    const auto texture = _atlasTextures.find(atlasId);
    if (source == nullptr || texture == _atlasTextures.end()
        || !texture->second.isValid()) {
        _atlasPicker->clearAtlas();
        if (auto* label = dynamic_cast<ayt::ui::TextLabel*>(
                _ui->findById("lbl_atlas_picker_meta"))) {
            label->setText(L"No sheet in this folder");
        }
        return;
    }

    std::vector<TileAtlasPicker::Cell> cells;
    for (const auto& [tileId, asset] : _model.document().tileAssets()) {
        if (asset.atlasId != atlasId) continue;
        cells.push_back({tileId, asset.sourceX, asset.sourceY,
                         asset.sourceWidth, asset.sourceHeight});
    }
    _atlasPicker->setAtlas(texture->second, *source, std::move(cells));
    _atlasPicker->setSelectedTileId(_model.selectedTileId());
    if (auto* label = dynamic_cast<ayt::ui::TextLabel*>(
            _ui->findById("lbl_atlas_picker_meta"))) {
        label->setText(fromUtf8(source->name) + L"  ·  click a cell");
    }
}

void TilemapEditorSession::chooseAtlasSource()
{
    if (!_atlasPathPicker || !_atlasImageLoader) {
        setStatus(L"Tile-sheet image loading is not configured");
        return;
    }
    const std::string path = _atlasPathPicker();
    if (path.empty()) return;
    AtlasImageData image;
    std::string error;
    if (!_atlasImageLoader(path, image, error) || !image.texture.isValid()
        || image.width == 0u || image.height == 0u) {
        setStatus(L"Tile-sheet load failed: " + fromUtf8(error));
        return;
    }
    const uint64_t pixelCount = static_cast<uint64_t>(image.width)
        * image.height;
    if (pixelCount > AtlasImageData::kMaxPixelCount) {
        setStatus(L"Tile-sheet load failed: image exceeds the 64-megapixel budget");
        return;
    }
    _pendingAtlasPath = path;
    _pendingAtlasImage = std::move(image);
    const uint32_t suggested = suggestedTileSize(
        _pendingAtlasImage.width, _pendingAtlasImage.height,
        _model.document().tileWidth());
    writeUInt("prop_import_tile_w", suggested);
    writeUInt("prop_import_tile_h", suggested);
    writeUInt("prop_import_margin_x", 0u);
    writeUInt("prop_import_margin_y", 0u);
    writeUInt("prop_import_spacing_x", 0u);
    writeUInt("prop_import_spacing_y", 0u);

    uint32_t firstTileId = 1u;
    if (!_model.document().tileAssets().empty()) {
        const uint32_t highest = _model.document().tileAssets().rbegin()->first;
        firstTileId = highest == (std::numeric_limits<uint32_t>::max)()
            ? highest : highest + 1u;
    }
    writeUInt("prop_import_first", firstTileId);
    const std::filesystem::path sourcePath = std::filesystem::u8path(path);
    std::string stem = pathPartUtf8(sourcePath.stem());
    if (stem.empty()) stem = "Imported";
    // Import destination is independent of the browsing selection. Reusing
    // _currentAssetFolder here made repeated imports accidentally produce
    // Tiles/A/A/B/... nesting. Users can still type an intentional nested
    // destination in the dialog.
    const std::string folder = TilemapDocument::normalizeAssetFolder(
        "Tiles/" + stem);
    if (auto* input = dynamic_cast<ayt::ui::TextInput*>(
            _ui->findById("prop_import_folder"))) {
        input->setText(fromUtf8(folder));
    }
    if (auto* label = dynamic_cast<ayt::ui::TextLabel*>(
            _ui->findById("lbl_import_source"))) {
        std::wostringstream text;
        text << fromUtf8(pathPartUtf8(sourcePath.filename()))
             << L"  ·  " << _pendingAtlasImage.width << L" × "
             << _pendingAtlasImage.height << L" px";
        label->setText(text.str());
    }
    updateAtlasImportPreview();
    setStatus(L"Tile sheet loaded; review the proposed grid, then import");
}

void TilemapEditorSession::updateAtlasImportPreview()
{
    if (_ui == nullptr) return;
    auto setInfo = [this](const std::wstring& text) {
        if (auto* label = dynamic_cast<ayt::ui::TextLabel*>(
                _ui->findById("lbl_import_info"))) {
            label->setText(text);
        }
    };
    if (_pendingAtlasImage.width == 0u
        || _pendingAtlasImage.height == 0u) {
        _pendingAtlasColumns = _pendingAtlasRows = 0u;
        _pendingAtlasCellIndices.clear();
        if (_atlasImportPreview != nullptr) {
            _atlasImportPreview->clearPreview();
        }
        setInfo(L"No image selected");
        return;
    }

    const uint32_t tileWidth = readUInt("prop_import_tile_w", 0u);
    const uint32_t tileHeight = readUInt("prop_import_tile_h", 0u);
    const uint32_t marginX = readUInt("prop_import_margin_x", 0u);
    const uint32_t marginY = readUInt("prop_import_margin_y", 0u);
    const uint32_t spacingX = readUInt("prop_import_spacing_x", 0u);
    const uint32_t spacingY = readUInt("prop_import_spacing_y", 0u);
    const uint64_t horizontalMargins = static_cast<uint64_t>(marginX) * 2u;
    const uint64_t verticalMargins = static_cast<uint64_t>(marginY) * 2u;
    if (tileWidth == 0u || tileHeight == 0u
        || horizontalMargins >= _pendingAtlasImage.width
        || verticalMargins >= _pendingAtlasImage.height
        || tileWidth > _pendingAtlasImage.width - horizontalMargins
        || tileHeight > _pendingAtlasImage.height - verticalMargins) {
        _pendingAtlasColumns = _pendingAtlasRows = 0u;
        _pendingAtlasCellIndices.clear();
        if (_atlasImportPreview != nullptr) {
            _atlasImportPreview->setPreview(
                _pendingAtlasImage.texture, _pendingAtlasImage.width,
                _pendingAtlasImage.height,
                0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u);
        }
        setInfo(L"Grid does not fit inside the image");
        return;
    }
    const uint64_t pitchX = static_cast<uint64_t>(tileWidth) + spacingX;
    const uint64_t pitchY = static_cast<uint64_t>(tileHeight) + spacingY;
    const uint64_t usableWidth = _pendingAtlasImage.width - horizontalMargins;
    const uint64_t usableHeight = _pendingAtlasImage.height - verticalMargins;
    _pendingAtlasColumns = static_cast<uint32_t>(
        1u + (usableWidth - tileWidth) / pitchX);
    _pendingAtlasRows = static_cast<uint32_t>(
        1u + (usableHeight - tileHeight) / pitchY);
    _pendingAtlasCellIndices.clear();
    const uint64_t total = static_cast<uint64_t>(_pendingAtlasColumns)
        * _pendingAtlasRows;
    if (total > TilemapDocument::kMaxAtlasCells) {
        _pendingAtlasColumns = _pendingAtlasRows = 0u;
        _pendingAtlasCellIndices.clear();
        if (_atlasImportPreview != nullptr) {
            _atlasImportPreview->setPreview(
                _pendingAtlasImage.texture, _pendingAtlasImage.width,
                _pendingAtlasImage.height,
                0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u);
        }
        setInfo(L"Grid contains too many cells");
        if (auto* button = dynamic_cast<ayt::ui::Button*>(
                _ui->findById("btn_import_commit"))) {
            button->setText(L"Import 0 Tiles");
        }
        return;
    }
    for (uint32_t index = 0u; index < static_cast<uint32_t>(total); ++index) {
        const uint32_t col = index % _pendingAtlasColumns;
        const uint32_t row = index / _pendingAtlasColumns;
        const uint32_t x = static_cast<uint32_t>(
            static_cast<uint64_t>(marginX) + col * pitchX);
        const uint32_t y = static_cast<uint32_t>(
            static_cast<uint64_t>(marginY) + row * pitchY);
        if (!_skipEmptyAtlasCells || atlasCellHasPixels(
                _pendingAtlasImage, x, y, tileWidth, tileHeight)) {
            _pendingAtlasCellIndices.push_back(index);
        }
    }
    if (_atlasImportPreview != nullptr) {
        _atlasImportPreview->setPreview(
            _pendingAtlasImage.texture, _pendingAtlasImage.width,
            _pendingAtlasImage.height, tileWidth, tileHeight,
            marginX, marginY, spacingX, spacingY,
            _pendingAtlasColumns, _pendingAtlasRows);
    }
    std::wostringstream info;
    info << _pendingAtlasColumns << L" × " << _pendingAtlasRows
         << L" grid  ·  " << _pendingAtlasCellIndices.size()
         << (_skipEmptyAtlasCells ? L" non-empty tiles" : L" tiles");
    setInfo(info.str());
    if (auto* button = dynamic_cast<ayt::ui::Button*>(
            _ui->findById("btn_import_commit"))) {
        button->setText(L"Import "
            + std::to_wstring(_pendingAtlasCellIndices.size()) + L" Tiles");
    }
}

void TilemapEditorSession::commitAtlasImport()
{
    updateAtlasImportPreview();
    if (_pendingAtlasCellIndices.empty() || _pendingAtlasColumns == 0u) {
        setStatus(L"No tile cells are available to import");
        return;
    }
    const uint32_t firstTileId = readUInt("prop_import_first", 0u);
    const uint64_t lastTileId = static_cast<uint64_t>(firstTileId)
        + _pendingAtlasCellIndices.size() - 1u;
    if (lastTileId > (std::numeric_limits<uint32_t>::max)()) {
        setStatus(L"The imported tile ID range overflows 32 bits");
        return;
    }
    for (size_t offset = 0u; offset < _pendingAtlasCellIndices.size(); ++offset) {
        const uint32_t tileId = firstTileId + static_cast<uint32_t>(offset);
        if (_model.document().tileAsset(tileId) != nullptr) {
            setStatus(L"Tile ID " + std::to_wstring(tileId)
                      + L" already exists; choose another first ID");
            return;
        }
    }

    uint32_t atlasId = 1u;
    if (!_model.document().tileAtlases().empty()) {
        const uint32_t highest = _model.document().tileAtlases().rbegin()->first;
        if (highest == (std::numeric_limits<uint32_t>::max)()) {
            setStatus(L"No atlas IDs remain");
            return;
        }
        atlasId = highest + 1u;
    }
    const uint32_t tileWidth = readUInt("prop_import_tile_w", 0u);
    const uint32_t tileHeight = readUInt("prop_import_tile_h", 0u);
    const uint32_t marginX = readUInt("prop_import_margin_x", 0u);
    const uint32_t marginY = readUInt("prop_import_margin_y", 0u);
    const uint32_t spacingX = readUInt("prop_import_spacing_x", 0u);
    const uint32_t spacingY = readUInt("prop_import_spacing_y", 0u);
    std::string stem = pathPartUtf8(
        std::filesystem::u8path(_pendingAtlasPath).stem());
    if (stem.empty()) stem = "Imported";
    std::string folder = "Tiles/" + stem;
    if (auto* input = dynamic_cast<ayt::ui::TextInput*>(
            _ui->findById("prop_import_folder"))) {
        folder = toUtf8(input->getText());
    }
    folder = TilemapDocument::normalizeAssetFolder(std::move(folder));

    TileAtlasSource source;
    source.atlasId = atlasId;
    source.name = stem;
    source.sourcePath = _pendingAtlasPath;
    source.imageWidth = _pendingAtlasImage.width;
    source.imageHeight = _pendingAtlasImage.height;
    source.tileWidth = tileWidth;
    source.tileHeight = tileHeight;
    source.marginX = marginX;
    source.marginY = marginY;
    source.spacingX = spacingX;
    source.spacingY = spacingY;
    source.columns = _pendingAtlasColumns;
    source.rows = _pendingAtlasRows;

    std::vector<AtlasTileImport> tiles;
    tiles.reserve(_pendingAtlasCellIndices.size());
    for (size_t offset = 0u; offset < _pendingAtlasCellIndices.size(); ++offset) {
        const uint32_t sourceIndex = _pendingAtlasCellIndices[offset];
        const uint32_t col = sourceIndex % _pendingAtlasColumns;
        const uint32_t row = sourceIndex / _pendingAtlasColumns;
        const uint32_t x = marginX + col * (tileWidth + spacingX);
        const uint32_t y = marginY + row * (tileHeight + spacingY);
        AtlasTileImport tile;
        tile.tileId = firstTileId + static_cast<uint32_t>(offset);
        std::ostringstream name;
        name << stem << " r" << row << " c" << col;
        tile.name = name.str();
        tile.sourceX = x;
        tile.sourceY = y;
        tile.sourceWidth = tileWidth;
        tile.sourceHeight = tileHeight;
        tile.previewRgba = atlasCellAverageColor(
            _pendingAtlasImage, x, y, tileWidth, tileHeight);
        tiles.push_back(std::move(tile));
    }
    const uint32_t firstImportedId = tiles.front().tileId;
    const size_t importedCount = tiles.size();
    if (!_model.importTileAtlas(source, folder, std::move(tiles))) {
        setStatus(L"Tile-sheet import was rejected; check grid and ID range");
        return;
    }
    _atlasTextures[atlasId] = _pendingAtlasImage.texture;
    _atlasTexturePaths[atlasId] = _pendingAtlasPath;
    selectTile(firstImportedId);
    syncAll();
    const uint64_t nextId = static_cast<uint64_t>(firstImportedId)
        + importedCount;
    if (nextId <= (std::numeric_limits<uint32_t>::max)()) {
        writeUInt("prop_import_first", static_cast<uint32_t>(nextId));
    }
    setStatus(L"Imported " + std::to_wstring(importedCount)
              + L" real tile images into " + fromUtf8(folder)
              + L"; browser stayed at " + fromUtf8(_currentAssetFolder));
    if (_atlasImportModal != nullptr) {
        _atlasImportModal->closeModal();
    }
}

void TilemapEditorSession::syncAtlasTextures()
{
    for (auto it = _atlasTextures.begin(); it != _atlasTextures.end();) {
        if (!_model.document().tileAtlases().contains(it->first)) {
            _atlasTexturePaths.erase(it->first);
            it = _atlasTextures.erase(it);
        } else {
            ++it;
        }
    }
    if (!_atlasImageLoader) return;
    for (const auto& [atlasId, source] : _model.document().tileAtlases()) {
        const auto path = _atlasTexturePaths.find(atlasId);
        const auto texture = _atlasTextures.find(atlasId);
        if (path != _atlasTexturePaths.end()
            && path->second == source.sourcePath
            && texture != _atlasTextures.end()
            && texture->second.isValid()) {
            continue;
        }
        AtlasImageData loaded;
        std::string ignored;
        if (_atlasImageLoader(source.sourcePath, loaded, ignored)
            && loaded.texture.isValid()) {
            _atlasTextures[atlasId] = loaded.texture;
            _atlasTexturePaths[atlasId] = source.sourcePath;
        }
    }
}

void TilemapEditorSession::syncColorPicker()
{
    if (_colorPicker == nullptr || _colorEditActive) {
        return;
    }
    _colorPicker->setColor(tileAuthoredTint(
        _model.document(), _model.selectedTileId()), false);
}

} // namespace ayt::ay2d::editor

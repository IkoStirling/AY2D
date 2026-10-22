#include "TilemapEditorSession.h"

#include "TileAtlasImportPreview.h"
#include "TileAtlasPicker.h"
#include "TilemapVisuals.h"

#include <AY2DEditor/TileAtlasImportModel.h>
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

std::string pathPartUtf8(const std::filesystem::path& path)
{
    const auto encoded = path.generic_u8string();
    return {encoded.begin(), encoded.end()};
}

std::string resolvedAtlasSourcePath(const TilemapDocument& document,
                                    const std::string& sourcePath)
{
    std::filesystem::path path = std::filesystem::u8path(sourcePath);
    if (!path.is_relative() || document.path().empty()) {
        return pathPartUtf8(path.lexically_normal());
    }
    const std::filesystem::path documentPath =
        std::filesystem::u8path(document.path());
    std::filesystem::path assetRoot;
    for (std::filesystem::path cursor = documentPath.parent_path();
         !cursor.empty(); cursor = cursor.parent_path()) {
        if (cursor.filename() == "Assets") {
            assetRoot = cursor;
            break;
        }
        const std::filesystem::path parent = cursor.parent_path();
        if (parent == cursor) break;
    }
    std::error_code error;
    const std::filesystem::path assetRelative = assetRoot / path;
    if (!assetRoot.empty()
        && std::filesystem::is_regular_file(assetRelative, error)
        && !error) {
        return pathPartUtf8(assetRelative.lexically_normal());
    }
    return pathPartUtf8(
        (documentPath.parent_path() / path).lexically_normal());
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
    const uint32_t suggested = suggestAtlasTileSize(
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

    std::string stem = pathPartUtf8(
        std::filesystem::u8path(_pendingAtlasPath).stem());
    if (stem.empty()) stem = "Imported";
    TileAtlasImportRequest request;
    request.atlasId = 1u;
    request.name = stem;
    request.sourcePath = _pendingAtlasPath;
    request.imageWidth = _pendingAtlasImage.width;
    request.imageHeight = _pendingAtlasImage.height;
    request.tileWidth = readUInt("prop_import_tile_w", 0u);
    request.tileHeight = readUInt("prop_import_tile_h", 0u);
    request.marginX = readUInt("prop_import_margin_x", 0u);
    request.marginY = readUInt("prop_import_margin_y", 0u);
    request.spacingX = readUInt("prop_import_spacing_x", 0u);
    request.spacingY = readUInt("prop_import_spacing_y", 0u);
    request.firstTileId = readUInt("prop_import_first", 0u);
    request.skipTransparent = _skipEmptyAtlasCells;
    if (auto* input = dynamic_cast<ayt::ui::TextInput*>(
            _ui->findById("prop_import_folder"))) {
        request.folder = toUtf8(input->getText());
    }
    const TileAtlasImportPlan plan = planTileAtlasImport(
        request, _pendingAtlasImage.bgraPixels);
    _pendingAtlasColumns = plan.source.columns;
    _pendingAtlasRows = plan.source.rows;
    _pendingAtlasCellIndices.clear();
    for (const AtlasTileImport& tile : plan.tiles) {
        const uint32_t column = (tile.sourceX - request.marginX)
            / (request.tileWidth + request.spacingX);
        const uint32_t row = (tile.sourceY - request.marginY)
            / (request.tileHeight + request.spacingY);
        _pendingAtlasCellIndices.push_back(
            row * _pendingAtlasColumns + column);
    }
    if (_atlasImportPreview != nullptr) {
        _atlasImportPreview->setPreview(
            _pendingAtlasImage.texture, _pendingAtlasImage.width,
            _pendingAtlasImage.height, request.tileWidth, request.tileHeight,
            request.marginX, request.marginY,
            request.spacingX, request.spacingY,
            _pendingAtlasColumns, _pendingAtlasRows);
    }
    if (!plan && plan.source.columns == 0u) {
        setInfo(fromUtf8(plan.error));
    } else {
        std::wostringstream info;
        info << _pendingAtlasColumns << L" × " << _pendingAtlasRows
             << L" grid  ·  " << plan.tiles.size()
             << (_skipEmptyAtlasCells ? L" non-empty tiles" : L" tiles");
        if (!plan.error.empty()) info << L"  ·  " << fromUtf8(plan.error);
        setInfo(info.str());
    }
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
    std::string stem = pathPartUtf8(
        std::filesystem::u8path(_pendingAtlasPath).stem());
    if (stem.empty()) stem = "Imported";
    std::string folder = "Tiles/" + stem;
    if (auto* input = dynamic_cast<ayt::ui::TextInput*>(
            _ui->findById("prop_import_folder"))) {
        folder = toUtf8(input->getText());
    }
    TileAtlasImportRequest request;
    request.atlasId = atlasId;
    request.name = stem;
    request.sourcePath = _pendingAtlasPath;
    request.imageWidth = _pendingAtlasImage.width;
    request.imageHeight = _pendingAtlasImage.height;
    request.tileWidth = readUInt("prop_import_tile_w", 0u);
    request.tileHeight = readUInt("prop_import_tile_h", 0u);
    request.marginX = readUInt("prop_import_margin_x", 0u);
    request.marginY = readUInt("prop_import_margin_y", 0u);
    request.spacingX = readUInt("prop_import_spacing_x", 0u);
    request.spacingY = readUInt("prop_import_spacing_y", 0u);
    request.firstTileId = firstTileId;
    request.folder = std::move(folder);
    request.skipTransparent = _skipEmptyAtlasCells;
    TileAtlasImportPlan plan = planTileAtlasImport(
        request, _pendingAtlasImage.bgraPixels);
    if (!plan) {
        setStatus(fromUtf8(plan.error));
        return;
    }
    const uint32_t firstImportedId = plan.tiles.front().tileId;
    const size_t importedCount = plan.tiles.size();
    const std::string importedFolder = plan.folder;
    if (!_model.importTileAtlas(
            plan.source, plan.folder, std::move(plan.tiles))) {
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
              + L" real tile images into " + fromUtf8(importedFolder)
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
        if (_atlasImageLoader(resolvedAtlasSourcePath(
                _model.document(), source.sourcePath), loaded, ignored)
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

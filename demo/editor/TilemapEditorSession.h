#pragma once

#include <AY2DEditor/TilemapEditorModel.h>
#include <AYUI/ColorPicker.h>
#include <AYUI/ImageTexture.h>
#include <AYUI/UIManager.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace ayt::ui {
class Button;
class ListView;
class Modal;
class TextInput;
class TextLabel;
class TileView;
class TreeView;
}

namespace ayt::ay2d::editor {

class TilemapCanvas;
class TileAtlasImportPreview;
class TileAtlasPicker;

struct AtlasImageData {
    static constexpr uint64_t kMaxPixelCount = 64u * 1024u * 1024u;

    uint32_t width = 0u;
    uint32_t height = 0u;
    // Four bytes per pixel in BGRA order, matching UIRenderBackend upload.
    std::vector<uint8_t> bgraPixels;
    ayt::ui::ImageTextureHandle texture;
};

class TilemapEditorSession {
public:
    using PathPicker = std::function<std::string()>;
    using TitleUpdater = std::function<void(const std::wstring&)>;
    using DiscardConfirmation = std::function<bool()>;
    using PaletteUpdater = std::function<void(
        const std::vector<ayt::ui::ColorPaletteBank>&)>;
    using AtlasImageLoader = std::function<bool(
        const std::string&, AtlasImageData&, std::string&)>;

    ~TilemapEditorSession();

    bool attach(ayt::ui::UIManager& ui);
    void detach();
    void pumpDeferred();

    void setOpenPathPicker(PathPicker picker) { _openPicker = std::move(picker); }
    void setSavePathPicker(PathPicker picker) { _savePicker = std::move(picker); }
    void setTitleUpdater(TitleUpdater updater) {
        _titleUpdater = std::move(updater);
    }
    void setDiscardConfirmation(DiscardConfirmation confirmation) {
        _discardConfirmation = std::move(confirmation);
    }
    void setPaletteTexture(const ayt::ui::ImageTextureHandle& texture) {
        _paletteTexture = texture;
    }
    void setColorPalettes(
        std::vector<ayt::ui::ColorPaletteBank> palettes) {
        _colorPalettes = std::move(palettes);
        if (_colorPicker != nullptr && !_colorPalettes.empty()) {
            _colorPicker->setPaletteBanks(_colorPalettes);
        }
    }
    void setPaletteUpdater(PaletteUpdater updater) {
        _paletteUpdater = std::move(updater);
    }
    void setAtlasPathPicker(PathPicker picker) {
        _atlasPathPicker = std::move(picker);
    }
    void setTilesetPathPicker(PathPicker picker) {
        _tilesetPathPicker = std::move(picker);
    }
    void setAtlasImageLoader(AtlasImageLoader loader) {
        _atlasImageLoader = std::move(loader);
    }

    bool open(const std::string& path);
    bool save();
    bool saveAs(const std::string& path);
    bool requestClose() const;
    bool onKeyDown(int keyCode);
    void onKeyUp(int keyCode);

private:
    enum class DeferredAction {
        None, Open, Save, SaveAs, ChooseAtlas, ImportTileset
    };

    void wireChrome();
    void newFromFields();
    void applyMapSettings();
    void shiftMapFromFields();
    void applyCollision();
    void applyAnimation();
    void addAnimationFrame();
    void removeAnimationFrame();
    void moveAnimationFrame(int direction);
    void syncAnimationFrames();
    void setTool(PaintTool tool);
    void selectTile(uint32_t tileId);
    void syncAll();
    void syncMapFields();
    void syncMetadataFields();
    void syncToolButtons();
    void syncViewButtons();
    void syncCanvasHeader();
    void refreshPalettePresentation();
    void syncLayers();
    void refreshAssetBrowser();
    void rebuildAssetFolderMapping();
    void refreshAssetList();
    void syncAtlasPicker();
    void prepareAtlasImportModal();
    void openAtlasImportDialog();
    void chooseAtlasSource();
    void updateAtlasImportPreview();
    void commitAtlasImport();
    void syncAtlasTextures();
    void syncColorPicker();
    void syncTerrains();
    void syncStamps();
    void syncTerrainRules();
    void syncTerrainRuleEditor();
    void beginTerrainRule();
    void applyTerrainRule();
    void removeTerrainRule();
    void cycleTerrainNeighbor(uint8_t bit);
    void applyTerrainDefinition();
    void removeTerrainDefinition();
    void beginNewTerrain();
    void addLayer();
    void renameLayer();
    void addAssetFolder();
    void moveSelectedTileToCurrentFolder();
    void setStatus(const std::wstring& text);
    void refreshTitle();
    bool focusedTextInput() const;
    bool confirmDiscardIfDirty() const;

    [[nodiscard]] uint32_t readUInt(const char* id, uint32_t fallback) const;
    void writeUInt(const char* id, uint32_t value);
    [[nodiscard]] std::vector<TileAnimationFrame> selectedAnimationFrames()
        const;
    [[nodiscard]] std::vector<AutoTileRule> editableTerrainRules() const;
    void storeEditableTerrainRules(std::vector<AutoTileRule> rules);

    ayt::ui::UIManager* _ui = nullptr;
    TilemapEditorModel _model;
    TilemapCanvas* _canvas = nullptr;
    TileAtlasImportPreview* _atlasImportPreview = nullptr;
    TileAtlasPicker* _atlasPicker = nullptr;
    ayt::ui::Modal* _atlasImportModal = nullptr;
    ayt::ui::TextLabel* _status = nullptr;
    ayt::ui::TileView* _palette = nullptr;
    ayt::ui::TreeView* _assetTree = nullptr;
    ayt::ui::ListView* _layerList = nullptr;
    ayt::ui::ListView* _terrainList = nullptr;
    ayt::ui::ListView* _stampList = nullptr;
    ayt::ui::ListView* _terrainRuleList = nullptr;
    ayt::ui::ListView* _animationFrameList = nullptr;
    ayt::ui::ColorPicker* _colorPicker = nullptr;
    ayt::ui::ImageTextureHandle _paletteTexture;
    PathPicker _openPicker;
    PathPicker _savePicker;
    PathPicker _atlasPathPicker;
    PathPicker _tilesetPathPicker;
    AtlasImageLoader _atlasImageLoader;
    TitleUpdater _titleUpdater;
    DiscardConfirmation _discardConfirmation;
    PaletteUpdater _paletteUpdater;
    DeferredAction _deferred = DeferredAction::None;
    bool _ctrlDown = false;
    bool _shiftDown = false;
    bool _spaceDown = false;
    bool _updatingAssetBrowser = false;
    bool _updatingLayers = false;
    bool _updatingTerrains = false;
    bool _updatingStamps = false;
    bool _updatingTerrainRules = false;
    bool _updatingAnimationFrames = false;
    bool _updatingShadowBrush = false;
    bool _colorEditActive = false;
    bool _skipEmptyAtlasCells = true;
    std::string _currentAssetFolder = "Tiles";
    std::string _pendingAtlasPath;
    AtlasImageData _pendingAtlasImage;
    uint32_t _pendingAtlasColumns = 0u;
    uint32_t _pendingAtlasRows = 0u;
    std::vector<uint32_t> _pendingAtlasCellIndices;
    std::map<uint32_t, ayt::ui::ImageTextureHandle> _atlasTextures;
    std::map<uint32_t, std::string> _atlasTexturePaths;
    std::vector<std::string> _assetFolderSourcePaths;
    std::vector<std::string> _assetFolderFlatPaths;
    std::vector<bool> _assetFolderExpanded;
    std::vector<uint32_t> _visibleTileIds;
    std::vector<uint32_t> _visibleTerrainIds;
    std::vector<uint32_t> _visibleStampIds;
    std::vector<AutoTileRule> _draftTerrainRules;
    int _terrainRuleIndex = -1;
    uint8_t _terrainRuleMatchMask = 0u;
    uint8_t _terrainRuleNeighborMask = 0u;
    int _animationFrameIndex = -1;
    std::vector<ayt::ui::ColorPaletteBank> _colorPalettes;
};

} // namespace ayt::ay2d::editor

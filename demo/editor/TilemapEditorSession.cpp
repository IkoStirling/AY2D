#include "TilemapEditorSession.h"

#include "TileAtlasImportPreview.h"
#include "TileAtlasPicker.h"
#include "TilemapCanvas.h"
#include "TilemapVisuals.h"

#include <AYUI/Button.h>
#include <AYUI/Box.h>
#include <AYUI/ColorPicker.h>
#include <AYUI/ComboBox.h>
#include <AYUI/ListView.h>
#include <AYUI/Menu.h>
#include <AYUI/MenuBar.h>
#include <AYUI/MenuItem.h>
#include <AYUI/Modal.h>
#include <AYUI/Panel.h>
#include <AYUI/Style.h>
#include <AYUI/TextInput.h>
#include <AYUI/TextLabel.h>
#include <AYUI/TileView.h>
#include <AYUI/TreeView.h>
#include <AYUI/UIKeyCode.h>
#include <AYUI/Widget.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <codecvt>
#include <filesystem>
#include <locale>
#include <limits>
#include <sstream>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ayt::ay2d::editor {
namespace {

bool readTileId(ayt::ui::UIManager* ui, const char* field,
                uint32_t& out)
{
    if (ui == nullptr) return false;
    const auto* input = dynamic_cast<ayt::ui::TextInput*>(ui->findById(field));
    if (input == nullptr || input->getText().empty()) return false;
    const std::wstring& text = input->getText();
    if (text.front() < L'0' || text.front() > L'9') return false;
    try {
        size_t read = 0u;
        const unsigned long long value = std::stoull(text, &read, 10);
        if (read != text.size()
            || value > (std::numeric_limits<uint32_t>::max)()) return false;
        out = static_cast<uint32_t>(value);
        return true;
    } catch (...) {
        return false;
    }
}

constexpr std::array<uint8_t, 16> kShadowBrushMasks{
    ShadowMask_All,
    ShadowMask_TopLeft | ShadowMask_TopRight,
    ShadowMask_BottomLeft | ShadowMask_BottomRight,
    ShadowMask_TopLeft | ShadowMask_BottomLeft,
    ShadowMask_TopRight | ShadowMask_BottomRight,
    ShadowMask_TopLeft, ShadowMask_TopRight,
    ShadowMask_BottomLeft, ShadowMask_BottomRight,
    ShadowMask_TopLeft | ShadowMask_BottomRight,
    ShadowMask_TopRight | ShadowMask_BottomLeft,
    0x07u, 0x0bu, 0x0du, 0x0eu,
    ShadowMask_None,
};

const std::vector<std::wstring>& shadowBrushLabels()
{
    static const std::vector<std::wstring> labels{
        L"Full", L"Top", L"Bottom", L"Left", L"Right",
        L"Top-left", L"Top-right", L"Bottom-left", L"Bottom-right",
        L"Diagonal \\", L"Diagonal /", L"Except BR", L"Except BL",
        L"Except TR", L"Except TL", L"Clear"};
    return labels;
}

const std::wstring& shadowBrushLabel(uint8_t mask)
{
    const auto found = std::find(
        kShadowBrushMasks.begin(), kShadowBrushMasks.end(), mask);
    const size_t index = found == kShadowBrushMasks.end()
        ? 0u : static_cast<size_t>(found - kShadowBrushMasks.begin());
    return shadowBrushLabels()[index];
}

std::wstring widenAscii(const std::string& text)
{
    return {text.begin(), text.end()};
}

std::string utf8(const std::wstring& text)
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

std::wstring wideUtf8(const std::string& text)
{
    try {
        return std::wstring_convert<std::codecvt_utf8<wchar_t>>{}.from_bytes(text);
    } catch (...) {
        return widenAscii(text);
    }
}

void installTilemapEditorStyles()
{
    ayt::ui::StyleSheet* sheet =
        ayt::ui::StyleManager::get().getStyleSheet();
    if (sheet == nullptr) {
        return;
    }

    auto surface = [](const ayt::math::FVector4& background,
                      const ayt::math::FVector4& border,
                      float borderWidth = 0.0f,
                      float radius = 0.0f) {
        ayt::ui::WidgetStyle style = ayt::ui::StyleBuilder::makeDefault();
        style.backgroundColor = background;
        style.borderColor = border;
        style.border.color = border;
        style.border.width = borderWidth;
        style.border.cornerRadius = radius;
        return style;
    };
    auto textStyle = [](int size, const ayt::math::FVector4& color,
                        bool bold) {
        ayt::ui::WidgetStyle style =
            ayt::ui::StyleBuilder::makeTextLabel();
        style.textColor = color;
        style.font.color = color;
        style.font.fontSize = size;
        style.font.bold = bold;
        return style;
    };

    sheet->setStyle("__tme_root", surface(
        {0.055f, 0.061f, 0.075f, 1.0f},
        {0.055f, 0.061f, 0.075f, 1.0f}));
    sheet->setStyle("__tme_titlebar", surface(
        {0.082f, 0.090f, 0.108f, 1.0f},
        {0.16f, 0.18f, 0.22f, 1.0f}));
    sheet->setStyle("__tme_commandbar", surface(
        {0.070f, 0.077f, 0.093f, 1.0f},
        {0.15f, 0.17f, 0.20f, 1.0f}));
    sheet->setStyle("__tme_sidebar", surface(
        {0.073f, 0.080f, 0.096f, 1.0f},
        {0.15f, 0.17f, 0.20f, 1.0f}, 1.0f));
    sheet->setStyle("__tme_canvas", surface(
        {0.095f, 0.104f, 0.123f, 1.0f},
        {0.20f, 0.23f, 0.28f, 1.0f}, 1.0f, 5.0f));
    sheet->setStyle("__tme_statusbar", surface(
        {0.060f, 0.067f, 0.080f, 1.0f},
        {0.14f, 0.16f, 0.19f, 1.0f}));

    ayt::ui::WidgetStyle command = ayt::ui::StyleBuilder::makeButton();
    command.backgroundColor = {0.14f, 0.15f, 0.18f, 1.0f};
    command.borderColor = {0.24f, 0.27f, 0.32f, 1.0f};
    command.border.color = command.borderColor;
    command.border.width = 1.0f;
    command.border.cornerRadius = 5.0f;
    command.textColor = {0.84f, 0.87f, 0.92f, 1.0f};
    command.font.color = command.textColor;
    command.font.fontSize = 12;
    command.backgroundStates.enabled = true;
    command.backgroundStates.normal = command.backgroundColor;
    command.backgroundStates.hovered = {0.19f, 0.21f, 0.25f, 1.0f};
    command.backgroundStates.pressed = {0.20f, 0.39f, 0.62f, 1.0f};
    command.backgroundStates.disabled = {0.10f, 0.11f, 0.13f, 1.0f};
    command.backgroundTransition.enabled = true;
    command.backgroundTransition.durationMs = 90.0f;
    sheet->setStyle("__tme_command", command);
    sheet->setStyle("color_picker_button", command);

    ayt::ui::WidgetStyle primary = command;
    primary.backgroundColor = {0.16f, 0.36f, 0.60f, 1.0f};
    primary.backgroundStates.normal = primary.backgroundColor;
    primary.backgroundStates.hovered = {0.19f, 0.43f, 0.70f, 1.0f};
    primary.backgroundStates.pressed = {0.13f, 0.31f, 0.52f, 1.0f};
    primary.borderColor = {0.33f, 0.58f, 0.86f, 1.0f};
    primary.border.color = primary.borderColor;
    sheet->setStyle("__tme_primary", primary);

    ayt::ui::WidgetStyle menuAnchor = command;
    menuAnchor.backgroundColor = {0.082f, 0.090f, 0.108f, 1.0f};
    menuAnchor.backgroundStates.normal = menuAnchor.backgroundColor;
    menuAnchor.backgroundStates.hovered = {0.16f, 0.18f, 0.22f, 1.0f};
    menuAnchor.border.width = 0.0f;
    sheet->setStyle("__tme_menu_anchor", menuAnchor);

    ayt::ui::WidgetStyle input = surface(
        {0.045f, 0.050f, 0.062f, 1.0f},
        {0.22f, 0.25f, 0.30f, 1.0f}, 1.0f, 4.0f);
    input.textColor = {0.86f, 0.89f, 0.94f, 1.0f};
    input.font.color = input.textColor;
    input.font.fontSize = 12;
    sheet->setStyle("__tme_input", input);
    sheet->setStyle("color_picker_input", input);
    sheet->setStyle("color_picker_palette", input);

    sheet->setStyle("__tme_heading", textStyle(
        13, {0.92f, 0.94f, 0.98f, 1.0f}, true));
    sheet->setStyle("__tme_title", textStyle(
        16, {0.94f, 0.96f, 1.0f, 1.0f}, true));
    sheet->setStyle("__tme_label", textStyle(
        12, {0.70f, 0.74f, 0.80f, 1.0f}, false));
    sheet->setStyle("__tme_muted", textStyle(
        11, {0.52f, 0.57f, 0.65f, 1.0f}, false));
    sheet->setStyle("__tme_accent", textStyle(
        11, {0.40f, 0.68f, 0.98f, 1.0f}, true));
    sheet->setStyle("__tme_mode", textStyle(
        13, {0.38f, 0.76f, 1.0f, 1.0f}, true));
    sheet->setStyle("__tme_mode_danger", textStyle(
        13, {1.0f, 0.56f, 0.27f, 1.0f}, true));
    ayt::ui::StyleManager::get().invalidateResolveCache();
}

} // namespace

TilemapEditorSession::~TilemapEditorSession()
{
    detach();
}

bool TilemapEditorSession::attach(ayt::ui::UIManager& ui)
{
    detach();
    installTilemapEditorStyles();
    _ui = &ui;
    auto* host = dynamic_cast<ayt::ui::Panel*>(ui.findById("canvas_host"));
    if (host == nullptr) {
        _ui = nullptr;
        return false;
    }
    _canvas = new TilemapCanvas(_model);
    host->addChild(_canvas);
    _canvas->setAtlasTextures(&_atlasTextures);
    if (auto* previewHost = dynamic_cast<ayt::ui::Panel*>(
            ui.findById("atlas_preview_host"))) {
        _atlasImportPreview = new TileAtlasImportPreview();
        previewHost->addChild(_atlasImportPreview);
    }
    if (auto* pickerHost = dynamic_cast<ayt::ui::Panel*>(
            ui.findById("atlas_picker_host"))) {
        _atlasPicker = new TileAtlasPicker();
        pickerHost->addChild(_atlasPicker);
        _atlasPicker->setOnTileSelected(
            [this](uint32_t tileId) { selectTile(tileId); });
        _atlasPicker->setOnStatus(
            [this](const std::wstring& text) { setStatus(text); });
    }
    _canvas->setOnEdited([this]() { syncAll(); });
    _canvas->setOnHoverChanged([this](TileCell cell) {
        if (cell.x < 0 || cell.y < 0
            || static_cast<uint32_t>(cell.x) >= _model.document().cols()
            || static_cast<uint32_t>(cell.y) >= _model.document().rows()) {
            setStatus(L"Ready — LMB paint | Space+drag pan | Wheel zoom");
            return;
        }
        std::wostringstream out;
        out << L"Cell " << cell.x << L", " << cell.y << L"  Tile "
            << _model.document().tileAt(static_cast<uint32_t>(cell.x),
                                        static_cast<uint32_t>(cell.y));
        const uint32_t terrainId = _model.document().terrainAt(
            static_cast<uint32_t>(cell.x), static_cast<uint32_t>(cell.y));
        if (terrainId != 0u) out << L"  Terrain " << terrainId;
        setStatus(out.str());
    });
    _canvas->setOnTilePicked([this](uint32_t tileId) { selectTile(tileId); });
    _canvas->setOnShadowMaskPicked([this](uint8_t mask) {
        syncToolButtons();
        syncCanvasHeader();
        setStatus(L"Picked shadow mask: " + shadowBrushLabel(mask));
    });
    _canvas->setOnColorSampled([this](const ayt::math::FVector4& color) {
        if (_colorPicker != nullptr) {
            _colorPicker->sampleColor(color);
            setStatus(L"Color sampled from the canvas");
        }
    });
    _canvas->setOnViewChanged([this](float zoomPercent) {
        if (_ui == nullptr) {
            return;
        }
        if (auto* label = dynamic_cast<ayt::ui::TextLabel*>(
                _ui->findById("lbl_zoom"))) {
            label->setText(std::to_wstring(
                static_cast<int>(std::round(zoomPercent))) + L"%");
        }
    });
    wireChrome();
    prepareAtlasImportModal();
    syncAll();
    _canvas->frameDocument();
    setStatus(L"Ready — paint a tile or choose a tool");
    return true;
}

void TilemapEditorSession::detach()
{
    if (_ui != nullptr) {
        if (auto* selector = dynamic_cast<ayt::ui::ComboBox*>(
                _ui->findById("shadow_mask_selector"))) {
            selector->setOnSelectionChanged({});
        }
    }
    if (_colorPicker != nullptr) {
        _colorPalettes = _colorPicker->paletteBanks();
        _colorPicker->setOnPaletteChanged({});
        _colorPicker->setOnColorInteractionStarted({});
        _colorPicker->setOnColorChanged({});
        _colorPicker->setOnColorCommitted({});
        _colorPicker->setOnEyedropperRequested({});
    }
    if (_terrainRuleList != nullptr) {
        _terrainRuleList->setOnSelectionChanged({});
    }
    if (_animationFrameList != nullptr) {
        _animationFrameList->setOnSelectionChanged({});
    }
    if (_canvas != nullptr) {
        ayt::ui::destroyWidgetTree(_canvas);
    }
    if (_atlasImportModal != nullptr) {
        ayt::ui::destroyWidgetTree(_atlasImportModal);
    } else if (_atlasImportPreview != nullptr) {
        ayt::ui::destroyWidgetTree(_atlasImportPreview);
    }
    if (_atlasPicker != nullptr) {
        ayt::ui::destroyWidgetTree(_atlasPicker);
    }
    _canvas = nullptr;
    _atlasImportPreview = nullptr;
    _atlasPicker = nullptr;
    _atlasImportModal = nullptr;
    _status = nullptr;
    _palette = nullptr;
    _assetTree = nullptr;
    _layerList = nullptr;
    _terrainList = nullptr;
    _terrainRuleList = nullptr;
    _animationFrameList = nullptr;
    _colorPicker = nullptr;
    _ui = nullptr;
    _deferred = DeferredAction::None;
    _ctrlDown = false;
    _shiftDown = false;
    _spaceDown = false;
    _updatingAssetBrowser = false;
    _updatingLayers = false;
    _updatingTerrains = false;
    _updatingTerrainRules = false;
    _updatingAnimationFrames = false;
    _updatingShadowBrush = false;
    _colorEditActive = false;
}

void TilemapEditorSession::prepareAtlasImportModal()
{
    if (_ui == nullptr || _atlasImportModal != nullptr) {
        return;
    }

    auto find = [this](const char* id) -> ayt::ui::Widget* {
        return _ui->findById(id);
    };
    ayt::ui::Widget* title = find("section_import");
    ayt::ui::Widget* hint = find("lbl_import_hint");
    ayt::ui::Widget* preview = find("atlas_preview_host");
    ayt::ui::Widget* source = find("lbl_import_source");
    ayt::ui::Widget* choose = find("btn_import_choose");
    ayt::ui::Widget* tileSize = find("row_import_tile_size");
    ayt::ui::Widget* margin = find("row_import_margin");
    ayt::ui::Widget* spacing = find("row_import_spacing");
    ayt::ui::Widget* first = find("row_import_first");
    ayt::ui::Widget* folder = find("prop_import_folder");
    ayt::ui::Widget* actions = find("row_import_actions");
    ayt::ui::Widget* info = find("lbl_import_info");
    ayt::ui::Widget* required[] = {
        title, hint, preview, source, choose, tileSize, margin, spacing,
        first, folder, actions, info};
    if (std::any_of(std::begin(required), std::end(required),
                    [](const ayt::ui::Widget* widget) {
                        return widget == nullptr;
                    })) {
        setStatus(L"Tile-sheet import dialog could not be constructed");
        return;
    }

    auto detachFromBox = [](ayt::ui::Widget* widget) {
        if (auto* box = dynamic_cast<ayt::ui::BoxBase*>(
                widget->getParent())) {
            box->removeWidget(widget);
        } else {
            widget->detachFromParent();
        }
    };
    for (ayt::ui::Widget* widget : required) {
        detachFromBox(widget);
    }

    auto* content = new ayt::ui::VBox();
    content->setStyleId("__tme_sidebar");
    content->setSpacing(10.0f);
    content->setPadding(16.0f, 14.0f, 16.0f, 16.0f);

    auto* header = new ayt::ui::HBox();
    header->setSpacing(8.0f);
    header->addWidget(title, 0.0f);
    auto* close = new ayt::ui::Button();
    close->setText(L"Close");
    close->setStyleId("__tme_command");
    close->setOnClicked([this]() {
        if (_atlasImportModal != nullptr) {
            _atlasImportModal->closeModal();
        }
    });
    header->addWidget(close, 72.0f);
    content->addWidget(header, 32.0f);

    auto* body = new ayt::ui::HBox();
    body->setSpacing(14.0f);
    auto* previewColumn = new ayt::ui::VBox();
    previewColumn->setSpacing(8.0f);
    auto* previewTitle = new ayt::ui::TextLabel();
    previewTitle->setText(L"Slice preview — verify every grid edge before importing");
    previewTitle->setStyleId("__tme_label");
    previewColumn->addWidget(previewTitle, 24.0f);
    previewColumn->addWidget(preview, 0.0f);
    body->addWidget(previewColumn, 0.0f);

    auto* controls = new ayt::ui::VBox();
    controls->setSpacing(7.0f);
    controls->addWidget(hint, 36.0f);
    controls->addWidget(source, 28.0f);
    controls->addWidget(choose, 32.0f);
    controls->addWidget(tileSize, 32.0f);
    controls->addWidget(margin, 32.0f);
    controls->addWidget(spacing, 32.0f);
    controls->addWidget(first, 32.0f);
    controls->addWidget(folder, 32.0f);
    controls->addWidget(info, 42.0f);
    controls->addWidget(actions, 32.0f);
    body->addWidget(controls, 330.0f);
    content->addWidget(body, 0.0f);

    _atlasImportModal = new ayt::ui::Modal();
    _atlasImportModal->setDismissOnDimmerClick(false);
    _atlasImportModal->setContentOwned(content);
}

void TilemapEditorSession::openAtlasImportDialog()
{
    if (_ui == nullptr || _atlasImportModal == nullptr) {
        setStatus(L"Tile-sheet import dialog is unavailable");
        return;
    }
    const ayt::math::FVector2 viewport = _ui->getClientSize();
    const ayt::math::FVector2 size{
        std::max(620.0f, std::min(1120.0f, viewport.x - 64.0f)),
        std::max(480.0f, std::min(720.0f, viewport.y - 64.0f))};
    _atlasImportModal->setSize(size);
    _atlasImportModal->setLayoutPositionManaged(false);
    _atlasImportModal->setPosition({
        std::max(0.0f, (viewport.x - size.x) * 0.5f),
        std::max(0.0f, (viewport.y - size.y) * 0.5f)});
    _atlasImportModal->openModal();
    _atlasImportModal->performLayout();
    setStatus(L"Tile-sheet import — choose an image and verify the grid");
}

void TilemapEditorSession::wireChrome()
{
    auto bind = [this](const char* id, std::function<void()> callback) {
        if (auto* button = dynamic_cast<ayt::ui::Button*>(_ui->findById(id))) {
            button->setOnClicked(std::move(callback));
        }
    };
    auto bindMenuItem = [this](const wchar_t* menuTitle,
                               const wchar_t* itemText,
                               std::function<void()> callback) {
        auto* bar = dynamic_cast<ayt::ui::MenuBar*>(
            _ui->findById("tilemap_menubar"));
        if (bar == nullptr) {
            return;
        }
        for (size_t menuIndex = 0; menuIndex < bar->getMenuCount();
             ++menuIndex) {
            if (bar->getMenuTitle(menuIndex) != menuTitle) {
                continue;
            }
            ayt::ui::Menu* menu = bar->getMenu(menuIndex);
            if (menu == nullptr) {
                return;
            }
            for (size_t itemIndex = 0; itemIndex < menu->getItemCount();
                 ++itemIndex) {
                ayt::ui::MenuItem* item = menu->getItem(itemIndex);
                if (item != nullptr && item->getText() == itemText) {
                    item->setOnActivate(std::move(callback));
                    return;
                }
            }
        }
    };
    if (auto* bar = dynamic_cast<ayt::ui::MenuBar*>(
            _ui->findById("tilemap_menubar"))) {
        for (ayt::ui::Widget* child : bar->getChildren()) {
            if (auto* anchor = dynamic_cast<ayt::ui::Button*>(child)) {
                anchor->setStyleId("__tme_menu_anchor");
                anchor->setPadding(10.0f, 4.0f, 10.0f, 4.0f);
            }
        }
    }

    bind("btn_new", [this]() { newFromFields(); });
    bind("btn_open", [this]() { _deferred = DeferredAction::Open; });
    bind("btn_save", [this]() { _deferred = DeferredAction::Save; });
    bind("btn_save_as", [this]() { _deferred = DeferredAction::SaveAs; });
    bind("btn_undo", [this]() {
        if (_model.undo()) syncAll();
    });
    bind("btn_redo", [this]() {
        if (_model.redo()) {
            syncAll();
            setStatus(L"Redid last change");
        } else {
            setStatus(L"Nothing to redo");
        }
    });
    bind("btn_select", [this]() { setTool(PaintTool::Selection); });
    bind("btn_pencil", [this]() { setTool(PaintTool::Pencil); });
    bind("btn_eraser", [this]() { setTool(PaintTool::Eraser); });
    bind("btn_fill", [this]() { setTool(PaintTool::FloodFill); });
    bind("btn_rectangle", [this]() { setTool(PaintTool::Rectangle); });
    bind("btn_outline", [this]() { setTool(PaintTool::RectangleOutline); });
    bind("btn_line", [this]() { setTool(PaintTool::Line); });
    bind("btn_shadow", [this]() {
        _model.setSelectedShadowMask(ShadowMask_All);
        setTool(PaintTool::Shadow);
    });
    bind("btn_shadow_clear", [this]() {
        _model.setSelectedShadowMask(ShadowMask_None);
        setTool(PaintTool::Shadow);
    });
    bind("btn_shadow_fill", [this]() { setTool(PaintTool::ShadowFill); });
    bind("btn_shadow_rectangle", [this]() {
        setTool(PaintTool::ShadowRectangle);
    });
    if (auto* selector = dynamic_cast<ayt::ui::ComboBox*>(
            _ui->findById("shadow_mask_selector"))) {
        selector->setItems(shadowBrushLabels());
        selector->setSelectedIndex(0);
        selector->setOnSelectionChanged([this](int index) {
            if (_updatingShadowBrush || index < 0
                || index >= static_cast<int>(kShadowBrushMasks.size())) {
                return;
            }
            _model.setSelectedShadowMask(
                kShadowBrushMasks[static_cast<size_t>(index)]);
            const PaintTool current = _model.tool();
            setTool(current == PaintTool::ShadowFill
                        || current == PaintTool::ShadowRectangle
                    ? current : PaintTool::Shadow);
        });
    }
    bind("btn_terrain", [this]() {
        if (_model.document().terrainDefinition(
                _model.selectedTerrainId()) == nullptr) {
            setStatus(L"Create or select a terrain rule first");
            return;
        }
        setTool(PaintTool::Terrain);
    });
    bind("btn_terrain_fill", [this]() {
        setTool(PaintTool::TerrainFill);
    });
    bind("btn_terrain_line", [this]() {
        setTool(PaintTool::TerrainLine);
    });
    bind("btn_terrain_rectangle", [this]() {
        setTool(PaintTool::TerrainRectangle);
    });
    bind("btn_terrain_outline", [this]() {
        setTool(PaintTool::TerrainRectangleOutline);
    });
    bind("btn_frame", [this]() { _canvas->frameDocument(); });
    bind("btn_grid", [this]() {
        _canvas->setShowGrid(!_canvas->showGrid());
        syncViewButtons();
        setStatus(_canvas->showGrid() ? L"Grid shown" : L"Grid hidden");
    });
    bind("btn_collision_view", [this]() {
        _canvas->setShowCollision(!_canvas->showCollision());
        syncViewButtons();
        setStatus(_canvas->showCollision()
            ? L"Collision overlay shown" : L"Collision overlay hidden");
    });
    bind("btn_shadow_view", [this]() {
        _canvas->setShowShadows(!_canvas->showShadows());
        syncViewButtons();
        setStatus(_canvas->showShadows()
            ? L"Shadow mask shown" : L"Shadow mask hidden");
    });
    bind("btn_apply_map", [this]() { applyMapSettings(); });
    bind("btn_shift_map", [this]() { shiftMapFromFields(); });
    bind("btn_apply_shadow_color", [this]() {
        const uint32_t color = readUInt(
            "prop_shadow_color", _model.document().shadowColor());
        const bool changed = _model.setShadowColor(color);
        syncAll();
        setStatus(changed ? L"Map shadow color updated"
                          : L"Map shadow color unchanged");
    });
    bind("btn_select_tile", [this]() {
        const uint32_t tileId = readUInt(
            "prop_selected", _model.selectedTileId());
        _model.ensureTileAsset(tileId, {}, _currentAssetFolder);
        selectTile(tileId);
        syncAll();
    });
    bind("btn_apply_collision", [this]() { applyCollision(); });
    bind("btn_apply_animation", [this]() { applyAnimation(); });
    bind("btn_animation_add", [this]() { addAnimationFrame(); });
    bind("btn_animation_remove", [this]() { removeAnimationFrame(); });
    bind("btn_animation_up", [this]() { moveAnimationFrame(-1); });
    bind("btn_animation_down", [this]() { moveAnimationFrame(1); });
    bind("btn_animation_preview", [this]() {
        if (_canvas == nullptr) return;
        _canvas->setAnimationPreviewEnabled(
            !_canvas->animationPreviewEnabled());
        syncAnimationFrames();
        setStatus(_canvas->animationPreviewEnabled()
            ? L"Tile animation preview playing"
            : L"Tile animation preview paused");
    });
    bind("btn_selection_flip_h", [this]() {
        const bool changed = _model.flipSelectionHorizontal();
        if (changed) syncAll();
        setStatus(changed ? L"Selection flipped horizontally"
                          : L"Select a non-symmetric region first");
    });
    bind("btn_selection_flip_v", [this]() {
        const bool changed = _model.flipSelectionVertical();
        if (changed) syncAll();
        setStatus(changed ? L"Selection flipped vertically"
                          : L"Select a non-symmetric region first");
    });
    bind("btn_selection_rotate", [this]() {
        const bool changed = _model.rotateSelectionClockwise();
        if (changed) syncAll();
        setStatus(changed ? L"Selection rotated clockwise"
                          : L"Selection cannot rotate at this map edge");
    });
    bind("btn_selection_stamp", [this]() {
        uint32_t stampId = 1u;
        if (!_model.document().tileStamps().empty()) {
            const uint32_t last = _model.document().tileStamps().rbegin()->first;
            if (last == (std::numeric_limits<uint32_t>::max)()) {
                setStatus(L"No free Stamp ID is available");
                return;
            }
            stampId = last + 1u;
        }
        const bool changed = _model.saveSelectionAsStamp(
            stampId, "Selection " + std::to_string(stampId));
        if (changed) {
            syncAll();
            setTool(PaintTool::Stamp);
        }
        setStatus(changed ? L"Selection saved as Stamp "
                                + std::to_wstring(stampId)
                          : L"Selection contains no usable tile assets");
    });
    bind("btn_stamp_flip_h", [this]() {
        const bool changed = _model.flipSelectedStampHorizontal();
        if (changed) syncAll();
        setStatus(changed ? L"Saved Stamp flipped horizontally"
                          : L"Select an asymmetric Stamp first");
    });
    bind("btn_stamp_flip_v", [this]() {
        const bool changed = _model.flipSelectedStampVertical();
        if (changed) syncAll();
        setStatus(changed ? L"Saved Stamp flipped vertically"
                          : L"Select an asymmetric Stamp first");
    });
    bind("btn_stamp_rotate", [this]() {
        const bool changed = _model.rotateSelectedStampClockwise();
        if (changed) syncAll();
        setStatus(changed ? L"Saved Stamp rotated clockwise"
                          : L"Stamp cannot rotate within its offset budget");
    });
    bind("btn_stamp_rename", [this]() {
        const auto* input = dynamic_cast<ayt::ui::TextInput*>(
            _ui->findById("prop_stamp_name"));
        const bool changed = input != nullptr
            && _model.renameSelectedStamp(utf8(input->getText()));
        if (changed) syncAll();
        setStatus(changed ? L"Saved Stamp renamed"
                          : L"Select a Stamp and enter a different name");
    });
    bind("btn_stamp_duplicate", [this]() {
        const bool changed = _model.duplicateSelectedStamp();
        if (changed) {
            syncAll();
            setTool(PaintTool::Stamp);
        }
        setStatus(changed ? L"Saved Stamp copied"
                          : L"Select a Stamp or free a Stamp slot first");
    });
    bind("btn_stamp_delete", [this]() {
        const uint32_t id = _model.selectedStampId();
        const bool changed = id != 0u && _model.removeTileStamp(id);
        if (changed) syncAll();
        setStatus(changed ? L"Saved Stamp removed"
                          : L"Select a saved Stamp first");
    });
    bind("btn_terrain_new", [this]() { beginNewTerrain(); });
    bind("btn_terrain_save", [this]() { applyTerrainDefinition(); });
    bind("btn_terrain_delete", [this]() { removeTerrainDefinition(); });
    bind("btn_terrain_rule_new", [this]() { beginTerrainRule(); });
    bind("btn_terrain_rule_apply", [this]() { applyTerrainRule(); });
    bind("btn_terrain_rule_delete", [this]() { removeTerrainRule(); });
    bind("terrain_neighbor_nw", [this]() { cycleTerrainNeighbor(7u); });
    bind("terrain_neighbor_n", [this]() { cycleTerrainNeighbor(0u); });
    bind("terrain_neighbor_ne", [this]() { cycleTerrainNeighbor(1u); });
    bind("terrain_neighbor_w", [this]() { cycleTerrainNeighbor(6u); });
    bind("terrain_neighbor_e", [this]() { cycleTerrainNeighbor(2u); });
    bind("terrain_neighbor_sw", [this]() { cycleTerrainNeighbor(5u); });
    bind("terrain_neighbor_s", [this]() { cycleTerrainNeighbor(4u); });
    bind("terrain_neighbor_se", [this]() { cycleTerrainNeighbor(3u); });
    bind("btn_terrain_use", [this]() {
        if (_model.document().terrainDefinition(
                _model.selectedTerrainId()) != nullptr) {
            setTool(PaintTool::Terrain);
        } else {
            setStatus(L"Create or select a terrain rule first");
        }
    });
    bind("btn_layer_add", [this]() { addLayer(); });
    bind("btn_layer_duplicate", [this]() {
        if (_model.duplicateLayer(_model.document().activeLayerIndex())) {
            syncAll();
            setStatus(L"Layer duplicated");
        } else {
            setStatus(L"Layer limit reached; duplicate was not created");
        }
    });
    bind("btn_layer_remove", [this]() {
        if (_model.removeLayer(_model.document().activeLayerIndex())) {
            syncAll();
            setStatus(L"Layer removed");
        } else {
            setStatus(L"A tilemap must keep at least one layer");
        }
    });
    bind("btn_layer_up", [this]() {
        if (_model.moveLayer(_model.document().activeLayerIndex(), 1)) {
            syncAll();
            setStatus(L"Layer moved toward the foreground");
        }
    });
    bind("btn_layer_down", [this]() {
        if (_model.moveLayer(_model.document().activeLayerIndex(), -1)) {
            syncAll();
            setStatus(L"Layer moved toward the background");
        }
    });
    bind("btn_layer_visible", [this]() {
        const size_t index = _model.document().activeLayerIndex();
        if (_model.document().layerCount() > index
            && _model.setLayerVisible(
                index, !_model.document().layers()[index].visible)) {
            syncAll();
        }
    });
    bind("btn_layer_rename", [this]() { renameLayer(); });
    bind("btn_layer_replace_tiles", [this]() {
        uint32_t fromTileId = 0u;
        uint32_t toTileId = 0u;
        if (!readTileId(_ui, "prop_replace_from", fromTileId)
            || !readTileId(_ui, "prop_replace_to", toTileId)) {
            setStatus(L"Enter valid From and To tile IDs");
            return;
        }
        const bool changed = _model.replaceManualTiles(fromTileId, toTileId);
        if (changed) syncAll();
        setStatus(changed ? L"Manual tiles replaced on active layer"
                          : L"No matching manual tiles on active layer");
    });
    bind("btn_selection_replace_tiles", [this]() {
        if (!_model.selection().valid) {
            setStatus(L"Select a map region before replacing tiles");
            return;
        }
        uint32_t fromTileId = 0u;
        uint32_t toTileId = 0u;
        if (!readTileId(_ui, "prop_replace_from", fromTileId)
            || !readTileId(_ui, "prop_replace_to", toTileId)) {
            setStatus(L"Enter valid From and To tile IDs");
            return;
        }
        const bool changed = _model.replaceManualTilesInSelection(
            fromTileId, toTileId);
        if (changed) syncAll();
        setStatus(changed ? L"Manual tiles replaced inside selection"
                          : L"No matching manual tiles inside selection");
    });
    bind("btn_asset_add_folder", [this]() { addAssetFolder(); });
    bind("btn_asset_move_here", [this]() {
        moveSelectedTileToCurrentFolder();
    });
    bind("btn_import_sheet", [this]() {
        openAtlasImportDialog();
    });
    bind("btn_import_tiled_tileset", [this]() {
        _deferred = DeferredAction::ImportTileset;
    });
    bind("btn_atlas_frame", [this]() {
        if (_atlasPicker != nullptr) _atlasPicker->frameAtlas();
    });
    bind("btn_import_choose", [this]() {
        _deferred = DeferredAction::ChooseAtlas;
    });
    bind("btn_import_skip_empty", [this]() {
        _skipEmptyAtlasCells = !_skipEmptyAtlasCells;
        if (auto* button = dynamic_cast<ayt::ui::Button*>(
                _ui->findById("btn_import_skip_empty"))) {
            button->setText(_skipEmptyAtlasCells
                ? L"Skip Empty: On" : L"Skip Empty: Off");
            button->setStyleId(_skipEmptyAtlasCells
                ? "__tme_primary" : "__tme_command");
        }
        updateAtlasImportPreview();
    });
    bind("btn_import_commit", [this]() { commitAtlasImport(); });
    bind("btn_tint_reset", [this]() {
        if (_model.setTileAssetTint(
                _model.selectedTileId(), 0xffffffffu)) {
            syncAll();
            setStatus(L"Tile render tint reset to unchanged");
        }
    });

    bindMenuItem(L"File", L"New", [this]() { newFromFields(); });
    bindMenuItem(L"File", L"Open", [this]() {
        _deferred = DeferredAction::Open;
    });
    bindMenuItem(L"File", L"Save", [this]() {
        _deferred = DeferredAction::Save;
    });
    bindMenuItem(L"File", L"Save As", [this]() {
        _deferred = DeferredAction::SaveAs;
    });
    bindMenuItem(L"Edit", L"Undo", [this]() {
        if (_model.undo()) syncAll();
    });
    bindMenuItem(L"Edit", L"Redo", [this]() {
        if (_model.redo()) {
            syncAll();
            setStatus(L"Redid last change");
        } else {
            setStatus(L"Nothing to redo");
        }
    });
    bindMenuItem(L"Edit", L"Copy Selection", [this]() {
        setStatus(_model.copySelection() ? L"Selection copied"
                                         : L"Nothing selected");
    });
    bindMenuItem(L"Edit", L"Cut Selection", [this]() {
        if (_model.cutSelection()) {
            syncAll();
            setStatus(L"Selection cut");
        } else setStatus(L"Nothing selected");
    });
    bindMenuItem(L"Edit", L"Paste Selection", [this]() {
        if (_model.pasteSelection()) {
            syncAll();
            setStatus(L"Selection pasted");
        } else setStatus(L"Clipboard is empty or does not fit");
    });
    bindMenuItem(L"Edit", L"Delete Selection", [this]() {
        if (_model.deleteSelection()) {
            syncAll();
            setStatus(L"Selection cleared");
        } else setStatus(L"Nothing selected");
    });
    bindMenuItem(L"View", L"Frame Map", [this]() {
        _canvas->frameDocument();
    });
    bindMenuItem(L"View", L"Toggle Grid", [this]() {
        _canvas->setShowGrid(!_canvas->showGrid());
        syncViewButtons();
    });
    bindMenuItem(L"View", L"Toggle Collision", [this]() {
        _canvas->setShowCollision(!_canvas->showCollision());
        syncViewButtons();
    });

    _status = dynamic_cast<ayt::ui::TextLabel*>(_ui->findById("lbl_status"));
    _assetTree = dynamic_cast<ayt::ui::TreeView*>(
        _ui->findById("tree_tile_assets"));
    _palette = dynamic_cast<ayt::ui::TileView*>(_ui->findById("tile_palette"));
    _layerList = dynamic_cast<ayt::ui::ListView*>(
        _ui->findById("layer_list"));
    _terrainList = dynamic_cast<ayt::ui::ListView*>(
        _ui->findById("terrain_list"));
    _stampList = dynamic_cast<ayt::ui::ListView*>(
        _ui->findById("stamp_list"));
    _terrainRuleList = dynamic_cast<ayt::ui::ListView*>(
        _ui->findById("terrain_rule_list"));
    _animationFrameList = dynamic_cast<ayt::ui::ListView*>(
        _ui->findById("animation_frame_list"));
    _colorPicker = dynamic_cast<ayt::ui::ColorPicker*>(
        _ui->findById("tile_color_picker"));

    if (_assetTree != nullptr) {
        _assetTree->setItemHeight(22.0f);
        _assetTree->setOnSelectionChanged([this](int index) {
            if (_updatingAssetBrowser || index < 0
                || index >= static_cast<int>(_assetFolderFlatPaths.size())) {
                return;
            }
            _currentAssetFolder = _assetFolderFlatPaths[index];
            refreshAssetList();
        });
        _assetTree->setOnExpandToggled([this](int index, bool expanded) {
            if (index < 0
                || index >= static_cast<int>(_assetFolderFlatPaths.size())) {
                return;
            }
            const std::string path = _assetFolderFlatPaths[index];
            for (size_t i = 0u; i < _assetFolderSourcePaths.size(); ++i) {
                if (_assetFolderSourcePaths[i] == path) {
                    _assetFolderExpanded[i] = expanded;
                    break;
                }
            }
            rebuildAssetFolderMapping();
        });
    }
    if (auto* search = dynamic_cast<ayt::ui::TextInput*>(
            _ui->findById("asset_search"))) {
        search->setOnTextChanged(
            [this](const std::wstring&) { refreshAssetList(); });
    }
    constexpr const char* importGridFields[] = {
        "prop_import_tile_w", "prop_import_tile_h",
        "prop_import_margin_x", "prop_import_margin_y",
        "prop_import_spacing_x", "prop_import_spacing_y"};
    for (const char* id : importGridFields) {
        if (auto* input = dynamic_cast<ayt::ui::TextInput*>(
                _ui->findById(id))) {
            input->setOnTextChanged(
                [this](const std::wstring&) { updateAtlasImportPreview(); });
        }
    }
    if (_palette != nullptr) {
        _palette->setTileSize({96.0f, 92.0f});
        _palette->setTileSpacing(6.0f);
        _palette->setContentPadding(4.0f);
        _palette->setLabelHeight(28.0f);
        _palette->setInfoStripHeight(14.0f);
        _palette->setThumbnailAspectRatio(1.0f);
        _palette->setOnSelectionChanged([this](int index) {
            if (!_updatingAssetBrowser && index >= 0
                && index < static_cast<int>(_visibleTileIds.size())) {
                selectTile(_visibleTileIds[index]);
            }
        });
    }
    if (_layerList != nullptr) {
        _layerList->setItemHeight(24.0f);
        _layerList->setOnSelectionChanged([this](int index) {
            if (_updatingLayers || index < 0) {
                return;
            }
            if (_model.setActiveLayer(static_cast<size_t>(index))) {
                syncLayers();
                syncCanvasHeader();
                if (_canvas != nullptr) _canvas->markDirty();
            }
        });
    }
    if (_terrainList != nullptr) {
        _terrainList->setItemHeight(24.0f);
        _terrainList->setOnSelectionChanged([this](int index) {
            if (_updatingTerrains || index < 0
                || index >= static_cast<int>(_visibleTerrainIds.size())) {
                return;
            }
            _model.setSelectedTerrainId(_visibleTerrainIds[index]);
            _terrainRuleIndex = -1;
            syncTerrains();
            syncCanvasHeader();
        });
    }
    if (_stampList != nullptr) {
        _stampList->setItemHeight(24.0f);
        _stampList->setOnSelectionChanged([this](int index) {
            if (_updatingStamps || index < 0
                || index >= static_cast<int>(_visibleStampIds.size())) return;
            if (_model.setSelectedStampId(_visibleStampIds[index])) {
                setTool(PaintTool::Stamp);
                syncStamps();
            }
        });
    }
    if (_terrainRuleList != nullptr) {
        _terrainRuleList->setItemHeight(24.0f);
        _terrainRuleList->setOnSelectionChanged([this](int index) {
            if (_updatingTerrainRules || index < 0) return;
            const auto rules = editableTerrainRules();
            if (index >= static_cast<int>(rules.size())) return;
            _terrainRuleIndex = index;
            const auto& rule = rules[static_cast<size_t>(index)];
            _terrainRuleMatchMask = rule.matchMask;
            _terrainRuleNeighborMask = rule.neighborMask;
            writeUInt("prop_terrain_rule_tile", rule.tileId);
            syncTerrainRuleEditor();
        });
    }
    if (_animationFrameList != nullptr) {
        _animationFrameList->setItemHeight(24.0f);
        _animationFrameList->setOnSelectionChanged([this](int index) {
            if (_updatingAnimationFrames || index < 0) return;
            const auto frames = selectedAnimationFrames();
            if (index >= static_cast<int>(frames.size())) return;
            _animationFrameIndex = index;
            const auto& frame = frames[static_cast<size_t>(index)];
            writeUInt("prop_animation_tile", frame.tileId);
            writeUInt("prop_animation_duration", frame.durationMs);
        });
    }
    if (_colorPicker != nullptr) {
        if (!_colorPalettes.empty()) {
            _colorPicker->setPaletteBanks(_colorPalettes);
        }
        _colorPicker->setOnPaletteChanged(
            [this](const std::vector<ayt::ui::ColorPaletteBank>& palettes) {
                _colorPalettes = palettes;
                if (_paletteUpdater) {
                    _paletteUpdater(_colorPalettes);
                }
            });
        _colorPicker->setOnColorInteractionStarted([this]() {
            if (!_colorEditActive) {
                _model.beginGesture();
                _colorEditActive = true;
            }
        });
        _colorPicker->setOnColorChanged(
            [this](const ayt::math::FVector4& color) {
                if (!_colorEditActive) {
                    _model.beginGesture();
                    _colorEditActive = true;
                }
                _model.document().setTileAssetTint(
                    _model.selectedTileId(), packPreviewColor(color));
                refreshPalettePresentation();
                if (_canvas != nullptr) _canvas->markDirty();
            });
        _colorPicker->setOnColorCommitted(
            [this](const ayt::math::FVector4&) {
                if (_colorEditActive) {
                    _model.endGesture();
                    _colorEditActive = false;
                    syncAll();
                }
            });
        _colorPicker->setOnEyedropperRequested([this]() {
            if (_canvas != nullptr) {
                _canvas->beginColorSample();
                setStatus(L"Eyedropper: click a tile on the canvas");
            }
        });
    }
}

void TilemapEditorSession::pumpDeferred()
{
    const DeferredAction action = std::exchange(_deferred, DeferredAction::None);
    if (action == DeferredAction::Open && _openPicker
        && confirmDiscardIfDirty()) {
        const std::string path = _openPicker();
        if (!path.empty()) open(path);
    } else if (action == DeferredAction::Save) {
        if (!save() && _savePicker) {
            const std::string path = _savePicker();
            if (!path.empty()) saveAs(path);
        }
    } else if (action == DeferredAction::SaveAs && _savePicker) {
        const std::string path = _savePicker();
        if (!path.empty()) saveAs(path);
    } else if (action == DeferredAction::ChooseAtlas) {
        chooseAtlasSource();
    } else if (action == DeferredAction::ImportTileset
               && _tilesetPathPicker) {
        const std::string path = _tilesetPathPicker();
        if (path.empty()) return;
        const size_t before = _model.document().tileAssets().size();
        std::vector<std::string> warnings;
        std::string error;
        if (!_model.importTiledTileset(path, &warnings, &error)) {
            setStatus(L"Tileset import failed: " + widenAscii(error));
            return;
        }
        syncAll();
        const size_t imported = _model.document().tileAssets().size() - before;
        setStatus(L"Imported " + std::to_wstring(imported)
            + L" Tiled tiles" + (warnings.empty() ? L""
                : L"; " + widenAscii(warnings.front())));
    }
}

bool TilemapEditorSession::open(const std::string& path)
{
    std::string error;
    if (!_model.open(path, &error)) {
        setStatus(L"Open failed: " + widenAscii(error));
        return false;
    }
    syncAll();
    _canvas->frameDocument();
    const auto name = std::filesystem::u8path(path).filename().generic_u8string();
    setStatus(L"Opened " + wideUtf8({name.begin(), name.end()}));
    return true;
}

bool TilemapEditorSession::save()
{
    std::string error;
    if (!_model.save({}, &error)) {
        setStatus(L"Save needs a path");
        return false;
    }
    syncAll();
    setStatus(L"Saved");
    return true;
}

bool TilemapEditorSession::saveAs(const std::string& path)
{
    std::string error;
    if (!_model.save(path, &error)) {
        setStatus(L"Save failed: " + widenAscii(error));
        return false;
    }
    syncAll();
    const auto name = std::filesystem::u8path(path).filename().generic_u8string();
    setStatus(L"Saved " + wideUtf8({name.begin(), name.end()}));
    return true;
}

void TilemapEditorSession::newFromFields()
{
    if (!confirmDiscardIfDirty()) {
        setStatus(L"New map cancelled");
        return;
    }
    if (!_model.newDocument(readUInt("prop_cols", 32u),
                            readUInt("prop_rows", 18u),
                            readUInt("prop_tile_w", 32u),
                            readUInt("prop_tile_h", 32u),
                            readUInt("prop_default", 0u))) {
        setStatus(L"Invalid map dimensions");
        return;
    }
    syncAll();
    _canvas->frameDocument();
    setStatus(L"New tilemap created");
}

void TilemapEditorSession::applyMapSettings()
{
    if (!_model.resizeMap(readUInt("prop_cols", _model.document().cols()),
                          readUInt("prop_rows", _model.document().rows()),
                          readUInt("prop_tile_w", _model.document().tileWidth()),
                          readUInt("prop_tile_h", _model.document().tileHeight()),
                          readUInt("prop_default", _model.document().defaultTileId()))) {
        setStatus(L"Invalid map dimensions");
        return;
    }
    syncAll();
    _canvas->frameDocument();
    setStatus(L"Map settings applied; overlapping cells preserved");
}

void TilemapEditorSession::shiftMapFromFields()
{
    const auto parseOffset = [this](const char* id, int32_t& result) {
        const auto* input = dynamic_cast<ayt::ui::TextInput*>(_ui->findById(id));
        if (input == nullptr) return false;
        try {
            size_t parsed = 0u;
            const long long value = std::stoll(input->getText(), &parsed, 10);
            if (parsed != input->getText().size()
                || value < (std::numeric_limits<int32_t>::min)()
                || value > (std::numeric_limits<int32_t>::max)()) return false;
            result = static_cast<int32_t>(value);
            return true;
        } catch (...) {
            return false;
        }
    };
    int32_t deltaCols = 0, deltaRows = 0;
    if (!parseOffset("prop_shift_x", deltaCols)
        || !parseOffset("prop_shift_y", deltaRows)) {
        setStatus(L"Enter whole-cell X and Y shifts");
        return;
    }
    if (!_model.shiftMap(deltaCols, deltaRows)) {
        setStatus(L"Shift must be smaller than the map and nonzero");
        return;
    }
    syncAll();
    setStatus(L"All layers and shadows shifted; clipped edges can be undone");
}

void TilemapEditorSession::applyCollision()
{
    const uint32_t tileId = _model.selectedTileId();
    _model.setCollisionFlags(tileId, readUInt("prop_collision", 0u));
    syncAll();
    setStatus(L"Collision flags updated for tile " + std::to_wstring(tileId));
}

void TilemapEditorSession::applyAnimation()
{
    std::vector<TileAnimationFrame> frames = selectedAnimationFrames();
    const uint32_t duration = readUInt("prop_animation_duration", 100u);
    if (duration == 0u) {
        setStatus(L"Animation frame duration must be greater than zero");
        return;
    }
    const TileAnimationFrame frame{
        readUInt("prop_animation_tile", _model.selectedTileId()), duration};
    if (_animationFrameIndex >= 0
        && _animationFrameIndex < static_cast<int>(frames.size())) {
        frames[static_cast<size_t>(_animationFrameIndex)] = frame;
    } else {
        frames.push_back(frame);
        _animationFrameIndex = static_cast<int>(frames.size() - 1u);
    }
    const uint32_t tileId = _model.selectedTileId();
    _model.setAnimation(tileId, std::move(frames));
    syncAll();
    setStatus(L"Animation frame applied to tile "
              + std::to_wstring(tileId));
}

void TilemapEditorSession::addAnimationFrame()
{
    auto frames = selectedAnimationFrames();
    frames.push_back({_model.selectedTileId(), 100u});
    _animationFrameIndex = static_cast<int>(frames.size() - 1u);
    _model.setAnimation(_model.selectedTileId(), std::move(frames));
    syncAll();
    setStatus(L"Animation frame added");
}

void TilemapEditorSession::removeAnimationFrame()
{
    auto frames = selectedAnimationFrames();
    if (_animationFrameIndex < 0
        || _animationFrameIndex >= static_cast<int>(frames.size())) {
        setStatus(L"Select an animation frame to remove");
        return;
    }
    frames.erase(frames.begin() + _animationFrameIndex);
    if (_animationFrameIndex >= static_cast<int>(frames.size())) {
        _animationFrameIndex = static_cast<int>(frames.size()) - 1;
    }
    _model.setAnimation(_model.selectedTileId(), std::move(frames));
    syncAll();
    setStatus(L"Animation frame removed");
}

void TilemapEditorSession::moveAnimationFrame(int direction)
{
    auto frames = selectedAnimationFrames();
    const int target = _animationFrameIndex + direction;
    if (_animationFrameIndex < 0
        || _animationFrameIndex >= static_cast<int>(frames.size())
        || target < 0 || target >= static_cast<int>(frames.size())) return;
    std::swap(frames[static_cast<size_t>(_animationFrameIndex)],
              frames[static_cast<size_t>(target)]);
    _animationFrameIndex = target;
    _model.setAnimation(_model.selectedTileId(), std::move(frames));
    syncAll();
    setStatus(L"Animation frame reordered");
}

std::vector<TileAnimationFrame>
TilemapEditorSession::selectedAnimationFrames() const
{
    const auto found = _model.document().animations().find(
        _model.selectedTileId());
    return found == _model.document().animations().end()
        ? std::vector<TileAnimationFrame>{} : found->second;
}

void TilemapEditorSession::syncAnimationFrames()
{
    if (_animationFrameList == nullptr || _ui == nullptr) return;
    const auto frames = selectedAnimationFrames();
    std::vector<std::wstring> labels;
    labels.reserve(frames.size());
    for (size_t index = 0u; index < frames.size(); ++index) {
        labels.push_back(std::to_wstring(index + 1u) + L".  Tile "
            + std::to_wstring(frames[index].tileId) + L"  ·  "
            + std::to_wstring(frames[index].durationMs) + L" ms");
    }
    if (_animationFrameIndex >= static_cast<int>(frames.size())) {
        _animationFrameIndex = static_cast<int>(frames.size()) - 1;
    }
    _updatingAnimationFrames = true;
    _animationFrameList->setItems(labels);
    _animationFrameList->setSelectedIndex(_animationFrameIndex);
    _updatingAnimationFrames = false;
    if (_animationFrameIndex >= 0) {
        const auto& frame = frames[static_cast<size_t>(_animationFrameIndex)];
        writeUInt("prop_animation_tile", frame.tileId);
        writeUInt("prop_animation_duration", frame.durationMs);
    } else {
        writeUInt("prop_animation_tile", _model.selectedTileId());
        writeUInt("prop_animation_duration", 100u);
    }
    if (auto* button = dynamic_cast<ayt::ui::Button*>(
            _ui->findById("btn_animation_preview"))) {
        const bool playing = _canvas != nullptr
            && _canvas->animationPreviewEnabled();
        button->setText(playing ? L"Pause" : L"Play");
        button->setStyleId(playing ? "__tme_primary" : "__tme_command");
    }
}

void TilemapEditorSession::syncTerrains()
{
    if (_terrainList == nullptr || _ui == nullptr) return;
    _visibleTerrainIds.clear();
    std::vector<std::wstring> items;
    for (const auto& [terrainId, terrain] : _model.document().terrains()) {
        _visibleTerrainIds.push_back(terrainId);
        items.push_back(wideUtf8(terrain.name) + L"  ·  ID "
                        + std::to_wstring(terrainId));
    }
    uint32_t selectedId = _model.selectedTerrainId();
    if (_model.document().terrainDefinition(selectedId) == nullptr) {
        selectedId = _visibleTerrainIds.empty() ? 0u : _visibleTerrainIds[0];
        _model.setSelectedTerrainId(selectedId);
    }
    if (selectedId == 0u && (_model.tool() == PaintTool::Terrain
        || _model.tool() == PaintTool::TerrainFill
        || _model.tool() == PaintTool::TerrainLine
        || _model.tool() == PaintTool::TerrainRectangle
        || _model.tool() == PaintTool::TerrainRectangleOutline)) {
        _model.setTool(PaintTool::Pencil);
    }
    _updatingTerrains = true;
    _terrainList->setItems(items);
    const auto selected = std::find(_visibleTerrainIds.begin(),
                                    _visibleTerrainIds.end(), selectedId);
    _terrainList->setSelectedIndex(selected == _visibleTerrainIds.end()
        ? -1 : static_cast<int>(std::distance(
            _visibleTerrainIds.begin(), selected)));
    _updatingTerrains = false;

    auto setText = [this](const char* id, const std::wstring& value) {
        if (auto* input = dynamic_cast<ayt::ui::TextInput*>(
                _ui->findById(id))) input->setText(value);
    };
    const TerrainDefinition* terrain =
        _model.document().terrainDefinition(selectedId);
    if (terrain == nullptr) {
        uint32_t nextId = 1u;
        while (_model.document().terrainDefinition(nextId) != nullptr) ++nextId;
        writeUInt("prop_terrain_id", nextId);
        setText("prop_terrain_name", L"Terrain " + std::to_wstring(nextId));
        writeUInt("prop_terrain_fallback", _model.selectedTileId());
        syncTerrainRules();
        return;
    }
    writeUInt("prop_terrain_id", terrain->terrainId);
    setText("prop_terrain_name", wideUtf8(terrain->name));
    writeUInt("prop_terrain_fallback", terrain->fallbackTileId);
    syncTerrainRules();
}

void TilemapEditorSession::syncStamps()
{
    if (_stampList == nullptr) return;
    _visibleStampIds.clear();
    std::vector<std::wstring> items;
    for (const auto& [stampId, stamp] : _model.document().tileStamps()) {
        _visibleStampIds.push_back(stampId);
        items.push_back(wideUtf8(stamp.name) + L"  ·  ID "
            + std::to_wstring(stampId) + L"  ·  "
            + std::to_wstring(stamp.cells.size()) + L" cells");
    }
    uint32_t selectedId = _model.selectedStampId();
    if (_model.document().tileStamp(selectedId) == nullptr) {
        selectedId = _visibleStampIds.empty() ? 0u : _visibleStampIds[0];
        if (selectedId != 0u) _model.setSelectedStampId(selectedId);
    }
    if (selectedId == 0u && _model.tool() == PaintTool::Stamp) {
        _model.setTool(PaintTool::Pencil);
    }
    _updatingStamps = true;
    _stampList->setItems(items);
    const auto selected = std::find(_visibleStampIds.begin(),
                                    _visibleStampIds.end(), selectedId);
    _stampList->setSelectedIndex(selected == _visibleStampIds.end()
        ? -1 : static_cast<int>(std::distance(
            _visibleStampIds.begin(), selected)));
    _updatingStamps = false;
    if (auto* input = dynamic_cast<ayt::ui::TextInput*>(
            _ui->findById("prop_stamp_name"))) {
        const TileStampDefinition* stamp = _model.document().tileStamp(selectedId);
        input->setText(stamp == nullptr ? L"" : wideUtf8(stamp->name));
    }
}

std::vector<AutoTileRule> TilemapEditorSession::editableTerrainRules() const
{
    const TerrainDefinition* terrain = _model.document().terrainDefinition(
        _model.selectedTerrainId());
    return terrain != nullptr ? terrain->rules : _draftTerrainRules;
}

void TilemapEditorSession::storeEditableTerrainRules(
    std::vector<AutoTileRule> rules)
{
    const TerrainDefinition* terrain = _model.document().terrainDefinition(
        _model.selectedTerrainId());
    if (terrain == nullptr) {
        _draftTerrainRules = std::move(rules);
        return;
    }
    TerrainDefinition updated = *terrain;
    updated.rules = std::move(rules);
    _model.setTerrainDefinition(std::move(updated));
}

void TilemapEditorSession::syncTerrainRules()
{
    if (_terrainRuleList == nullptr || _ui == nullptr) return;
    const auto rules = editableTerrainRules();
    std::vector<std::wstring> labels;
    labels.reserve(rules.size());
    constexpr std::array<const wchar_t*, 8> names{
        L"N", L"NE", L"E", L"SE", L"S", L"SW", L"W", L"NW"};
    for (size_t index = 0u; index < rules.size(); ++index) {
        std::wostringstream label;
        label << index + 1u << L". ";
        for (size_t direction = 0u; direction < names.size(); ++direction) {
            const uint8_t value = kTerrainCanvasDirectionMasks[direction];
            const wchar_t state = (rules[index].matchMask & value) == 0u
                ? L'*' : (rules[index].neighborMask & value) != 0u
                    ? L'1' : L'0';
            if (direction > 0u) label << L' ';
            label << names[direction] << state;
        }
        label << L"  → Tile " << rules[index].tileId;
        labels.push_back(label.str());
    }
    if (_terrainRuleIndex >= static_cast<int>(rules.size())) {
        _terrainRuleIndex = static_cast<int>(rules.size()) - 1;
    }
    _updatingTerrainRules = true;
    _terrainRuleList->setItems(labels);
    _terrainRuleList->setSelectedIndex(_terrainRuleIndex);
    _updatingTerrainRules = false;
    if (_terrainRuleIndex >= 0) {
        const auto& rule = rules[static_cast<size_t>(_terrainRuleIndex)];
        _terrainRuleMatchMask = rule.matchMask;
        _terrainRuleNeighborMask = rule.neighborMask;
        writeUInt("prop_terrain_rule_tile", rule.tileId);
    } else {
        _terrainRuleMatchMask = 0u;
        _terrainRuleNeighborMask = 0u;
        writeUInt("prop_terrain_rule_tile", _model.selectedTileId());
    }
    syncTerrainRuleEditor();
}

void TilemapEditorSession::syncTerrainRuleEditor()
{
    if (_ui == nullptr) return;
    struct NeighborButton {
        const char* id;
        const wchar_t* label;
        uint8_t direction;
    };
    constexpr NeighborButton buttons[] = {
        {"terrain_neighbor_nw", L"NW", 7u},
        {"terrain_neighbor_n", L"N", 0u},
        {"terrain_neighbor_ne", L"NE", 1u},
        {"terrain_neighbor_w", L"W", 6u},
        {"terrain_neighbor_e", L"E", 2u},
        {"terrain_neighbor_sw", L"SW", 5u},
        {"terrain_neighbor_s", L"S", 4u},
        {"terrain_neighbor_se", L"SE", 3u},
    };
    for (const auto& entry : buttons) {
        auto* button = dynamic_cast<ayt::ui::Button*>(
            _ui->findById(entry.id));
        if (button == nullptr) continue;
        const uint8_t value = kTerrainCanvasDirectionMasks[entry.direction];
        const wchar_t state = (_terrainRuleMatchMask & value) == 0u
            ? L'*' : (_terrainRuleNeighborMask & value) != 0u ? L'1' : L'0';
        button->setText(std::wstring(entry.label) + L" " + state);
        button->setStyleId(state == L'*' ? "__tme_command"
                                         : "__tme_primary");
    }
}

void TilemapEditorSession::beginTerrainRule()
{
    _terrainRuleIndex = -1;
    _terrainRuleMatchMask = 0u;
    _terrainRuleNeighborMask = 0u;
    writeUInt("prop_terrain_rule_tile", _model.selectedTileId());
    if (_terrainRuleList != nullptr) {
        _updatingTerrainRules = true;
        _terrainRuleList->setSelectedIndex(-1);
        _updatingTerrainRules = false;
    }
    syncTerrainRuleEditor();
    setStatus(L"New auto-tile rule: click neighbors, choose output tile");
}

void TilemapEditorSession::cycleTerrainNeighbor(uint8_t direction)
{
    if (direction >= 8u) return;
    const uint8_t value = kTerrainCanvasDirectionMasks[direction];
    if ((_terrainRuleMatchMask & value) == 0u) {
        _terrainRuleMatchMask = static_cast<uint8_t>(
            _terrainRuleMatchMask | value);
        _terrainRuleNeighborMask = static_cast<uint8_t>(
            _terrainRuleNeighborMask | value);
    } else if ((_terrainRuleNeighborMask & value) != 0u) {
        _terrainRuleNeighborMask = static_cast<uint8_t>(
            _terrainRuleNeighborMask & ~value);
    } else {
        _terrainRuleMatchMask = static_cast<uint8_t>(
            _terrainRuleMatchMask & ~value);
    }
    syncTerrainRuleEditor();
}

void TilemapEditorSession::applyTerrainRule()
{
    auto rules = editableTerrainRules();
    AutoTileRule rule;
    rule.matchMask = _terrainRuleMatchMask;
    rule.neighborMask = _terrainRuleNeighborMask;
    rule.tileId = readUInt(
        "prop_terrain_rule_tile", _model.selectedTileId());
    if (_terrainRuleIndex >= 0
        && _terrainRuleIndex < static_cast<int>(rules.size())) {
        rules[static_cast<size_t>(_terrainRuleIndex)] = rule;
    } else {
        rules.push_back(rule);
        _terrainRuleIndex = static_cast<int>(rules.size() - 1u);
    }
    storeEditableTerrainRules(std::move(rules));
    if (_model.document().terrainDefinition(
            _model.selectedTerrainId()) != nullptr) {
        syncAll();
    } else {
        syncTerrainRules();
    }
    setStatus(L"Auto-tile neighbor rule applied");
}

void TilemapEditorSession::removeTerrainRule()
{
    auto rules = editableTerrainRules();
    if (_terrainRuleIndex < 0
        || _terrainRuleIndex >= static_cast<int>(rules.size())) {
        setStatus(L"Select an auto-tile rule to remove");
        return;
    }
    rules.erase(rules.begin() + _terrainRuleIndex);
    if (_terrainRuleIndex >= static_cast<int>(rules.size())) {
        _terrainRuleIndex = static_cast<int>(rules.size()) - 1;
    }
    storeEditableTerrainRules(std::move(rules));
    if (_model.document().terrainDefinition(
            _model.selectedTerrainId()) != nullptr) {
        syncAll();
    } else {
        syncTerrainRules();
    }
    setStatus(L"Auto-tile neighbor rule removed");
}

void TilemapEditorSession::beginNewTerrain()
{
    uint32_t nextId = 1u;
    while (_model.document().terrainDefinition(nextId) != nullptr) ++nextId;
    _model.setSelectedTerrainId(0u);
    if (_model.tool() == PaintTool::Terrain
        || _model.tool() == PaintTool::TerrainFill
        || _model.tool() == PaintTool::TerrainLine
        || _model.tool() == PaintTool::TerrainRectangle
        || _model.tool() == PaintTool::TerrainRectangleOutline) {
        _model.setTool(PaintTool::Pencil);
        syncToolButtons();
        syncCanvasHeader();
        if (_canvas != nullptr) _canvas->markDirty();
    }
    _updatingTerrains = true;
    if (_terrainList != nullptr) _terrainList->setSelectedIndex(-1);
    _updatingTerrains = false;
    writeUInt("prop_terrain_id", nextId);
    if (auto* input = dynamic_cast<ayt::ui::TextInput*>(
            _ui->findById("prop_terrain_name"))) {
        input->setText(L"Terrain " + std::to_wstring(nextId));
    }
    writeUInt("prop_terrain_fallback", _model.selectedTileId());
    _draftTerrainRules.clear();
    _terrainRuleIndex = -1;
    syncTerrainRules();
    setStatus(L"New terrain: add visual neighbor rules, then save");
}

void TilemapEditorSession::applyTerrainDefinition()
{
    const uint32_t terrainId = readUInt("prop_terrain_id", 0u);
    if (terrainId == 0u) {
        setStatus(L"Terrain ID 0 is reserved for no terrain");
        return;
    }
    TerrainDefinition definition;
    definition.terrainId = terrainId;
    definition.fallbackTileId = readUInt(
        "prop_terrain_fallback", _model.selectedTileId());
    if (auto* input = dynamic_cast<ayt::ui::TextInput*>(
            _ui->findById("prop_terrain_name"))) {
        definition.name = utf8(input->getText());
    }
    definition.rules = editableTerrainRules();
    const bool changed = _model.setTerrainDefinition(std::move(definition));
    _model.setSelectedTerrainId(terrainId);
    _draftTerrainRules.clear();
    _terrainRuleIndex = -1;
    syncAll();
    setTool(PaintTool::Terrain);
    setStatus(changed ? L"Terrain saved; auto terrain brush active"
                      : L"Terrain unchanged; auto terrain brush active");
}

void TilemapEditorSession::removeTerrainDefinition()
{
    const uint32_t terrainId = _model.selectedTerrainId();
    if (_model.removeTerrainDefinition(terrainId)) {
        _draftTerrainRules.clear();
        _terrainRuleIndex = -1;
        syncAll();
        setStatus(L"Terrain rule removed; resolved tiles kept as manual tiles");
    } else {
        setStatus(L"Select a terrain rule to remove");
    }
}

void TilemapEditorSession::setTool(PaintTool tool)
{
    if (tool == PaintTool::Stamp
        && _model.document().tileStamp(_model.selectedStampId()) == nullptr) {
        setStatus(L"Create or select a saved Stamp first");
        return;
    }
    if ((tool == PaintTool::Terrain || tool == PaintTool::TerrainFill
         || tool == PaintTool::TerrainLine
         || tool == PaintTool::TerrainRectangle
         || tool == PaintTool::TerrainRectangleOutline)
        && _model.document().terrainDefinition(
            _model.selectedTerrainId()) == nullptr) {
        setStatus(L"Create or select a terrain rule first");
        return;
    }
    if ((tool == PaintTool::Shadow || tool == PaintTool::ShadowFill
         || tool == PaintTool::ShadowRectangle)
        && _canvas != nullptr) {
        _canvas->setShowShadows(true);
    }
    _model.setTool(tool);
    syncToolButtons();
    syncCanvasHeader();
    if (_canvas != nullptr) _canvas->markDirty();
    switch (tool) {
    case PaintTool::Selection: setStatus(L"Tool: Selection (M)"); break;
    case PaintTool::Pencil: setStatus(L"Tool: Pencil (P)"); break;
    case PaintTool::Eraser: setStatus(L"Tool: Eraser (E)"); break;
    case PaintTool::FloodFill: setStatus(L"Tool: Flood fill (F)"); break;
    case PaintTool::Rectangle: setStatus(L"Tool: Rectangle (R)"); break;
    case PaintTool::RectangleOutline: setStatus(L"Tool: Outline (O)"); break;
    case PaintTool::Line: setStatus(L"Tool: Line (L)"); break;
    case PaintTool::Terrain: setStatus(L"Tool: Auto terrain (T)"); break;
    case PaintTool::TerrainFill: setStatus(L"Tool: Terrain fill (Shift+T)"); break;
    case PaintTool::TerrainLine: setStatus(L"Tool: Terrain line (Shift+L)"); break;
    case PaintTool::TerrainRectangle: setStatus(L"Tool: Terrain rectangle (Shift+R)"); break;
    case PaintTool::TerrainRectangleOutline: setStatus(L"Tool: Terrain outline (Shift+O)"); break;
    case PaintTool::Stamp: setStatus(L"Tool: Stamp (S)"); break;
    case PaintTool::Shadow: setStatus(L"Tool: Shadow mask (H)"); break;
    case PaintTool::ShadowFill: setStatus(L"Tool: Shadow region fill"); break;
    case PaintTool::ShadowRectangle: setStatus(L"Tool: Shadow rectangle"); break;
    }
}

void TilemapEditorSession::selectTile(uint32_t tileId)
{
    const bool leftEraser = _model.tool() == PaintTool::Eraser;
    if (tileId != _model.selectedTileId()) {
        _animationFrameIndex = -1;
    }
    _model.setSelectedTileId(tileId);
    if (leftEraser) {
        _model.setTool(PaintTool::Pencil);
        syncToolButtons();
    }
    if (_palette != nullptr) {
        const auto found = std::find(
            _visibleTileIds.begin(), _visibleTileIds.end(), tileId);
        if (found != _visibleTileIds.end()) {
            _updatingAssetBrowser = true;
            _palette->setSelectedIndex(static_cast<int>(std::distance(
                _visibleTileIds.begin(), found)));
            _updatingAssetBrowser = false;
        }
    }
    writeUInt("prop_selected", tileId);
    syncMetadataFields();
    syncCanvasHeader();
    refreshPalettePresentation();
    syncAtlasPicker();
    syncColorPicker();
    if (_canvas != nullptr) {
        _canvas->markDirty();
    }
    setStatus(L"Selected tile " + std::to_wstring(tileId)
        + (leftEraser ? L" — switched from Eraser to Pencil" : L""));
}

void TilemapEditorSession::syncAll()
{
    syncAtlasTextures();
    syncMapFields();
    writeUInt("prop_selected", _model.selectedTileId());
    syncMetadataFields();
    syncTerrains();
    syncStamps();
    syncToolButtons();
    syncViewButtons();
    syncCanvasHeader();
    syncLayers();
    refreshAssetBrowser();
    syncColorPicker();
    refreshPalettePresentation();
    refreshTitle();
    if (_canvas != nullptr) _canvas->markDirty();
}

void TilemapEditorSession::syncMapFields()
{
    writeUInt("prop_cols", _model.document().cols());
    writeUInt("prop_rows", _model.document().rows());
    writeUInt("prop_tile_w", _model.document().tileWidth());
    writeUInt("prop_tile_h", _model.document().tileHeight());
    writeUInt("prop_default", _model.document().defaultTileId());
    writeUInt("prop_shadow_color", _model.document().shadowColor());
}

void TilemapEditorSession::syncMetadataFields()
{
    writeUInt("prop_collision",
              _model.document().collisionFlagsFor(_model.selectedTileId()));
    syncAnimationFrames();
}

void TilemapEditorSession::syncToolButtons()
{
    if (_ui == nullptr) {
        return;
    }
    struct ToolButton {
        const char* id;
        PaintTool tool;
    };
    constexpr ToolButton buttons[] = {
        {"btn_select", PaintTool::Selection},
        {"btn_pencil", PaintTool::Pencil},
        {"btn_eraser", PaintTool::Eraser},
        {"btn_fill", PaintTool::FloodFill},
        {"btn_rectangle", PaintTool::Rectangle},
        {"btn_outline", PaintTool::RectangleOutline},
        {"btn_line", PaintTool::Line},
        {"btn_terrain", PaintTool::Terrain},
        {"btn_terrain_fill", PaintTool::TerrainFill},
        {"btn_terrain_line", PaintTool::TerrainLine},
        {"btn_terrain_rectangle", PaintTool::TerrainRectangle},
        {"btn_terrain_outline", PaintTool::TerrainRectangleOutline},
    };
    for (const ToolButton& entry : buttons) {
        if (auto* button = dynamic_cast<ayt::ui::Button*>(
                _ui->findById(entry.id))) {
            button->setStyleId(
                entry.tool == _model.tool()
                    ? "__tme_primary" : "__tme_command");
        }
    }
    if (auto* button = dynamic_cast<ayt::ui::Button*>(
            _ui->findById("btn_shadow"))) {
        button->setStyleId(_model.tool() == PaintTool::Shadow
                && _model.selectedShadowMask() != ShadowMask_None
            ? "__tme_primary" : "__tme_command");
    }
    if (auto* button = dynamic_cast<ayt::ui::Button*>(
            _ui->findById("btn_shadow_clear"))) {
        button->setStyleId(_model.tool() == PaintTool::Shadow
                && _model.selectedShadowMask() == ShadowMask_None
            ? "__tme_primary" : "__tme_command");
    }
    if (auto* button = dynamic_cast<ayt::ui::Button*>(
            _ui->findById("btn_shadow_fill"))) {
        button->setStyleId(_model.tool() == PaintTool::ShadowFill
            ? "__tme_primary" : "__tme_command");
    }
    if (auto* button = dynamic_cast<ayt::ui::Button*>(
            _ui->findById("btn_shadow_rectangle"))) {
        button->setStyleId(_model.tool() == PaintTool::ShadowRectangle
            ? "__tme_primary" : "__tme_command");
    }
    if (auto* selector = dynamic_cast<ayt::ui::ComboBox*>(
            _ui->findById("shadow_mask_selector"))) {
        const auto selected = std::find(
            kShadowBrushMasks.begin(), kShadowBrushMasks.end(),
            _model.selectedShadowMask());
        _updatingShadowBrush = true;
        selector->setSelectedIndex(selected == kShadowBrushMasks.end() ? 0
            : static_cast<int>(selected - kShadowBrushMasks.begin()));
        _updatingShadowBrush = false;
    }
    if (auto* button = dynamic_cast<ayt::ui::Button*>(
            _ui->findById("btn_undo"))) {
        button->setEnabled(_model.canUndo());
    }
    if (auto* button = dynamic_cast<ayt::ui::Button*>(
            _ui->findById("btn_redo"))) {
        button->setEnabled(_model.canRedo());
    }
}

void TilemapEditorSession::syncViewButtons()
{
    if (_ui == nullptr || _canvas == nullptr) {
        return;
    }
    if (auto* button = dynamic_cast<ayt::ui::Button*>(
            _ui->findById("btn_grid"))) {
        button->setStyleId(
            _canvas->showGrid() ? "__tme_primary" : "__tme_command");
    }
    if (auto* button = dynamic_cast<ayt::ui::Button*>(
            _ui->findById("btn_collision_view"))) {
        button->setStyleId(
            _canvas->showCollision() ? "__tme_primary" : "__tme_command");
    }
    if (auto* button = dynamic_cast<ayt::ui::Button*>(
            _ui->findById("btn_shadow_view"))) {
        button->setStyleId(
            _canvas->showShadows() ? "__tme_primary" : "__tme_command");
    }
}

void TilemapEditorSession::syncCanvasHeader()
{
    if (_ui == nullptr) {
        return;
    }
    if (auto* label = dynamic_cast<ayt::ui::TextLabel*>(
            _ui->findById("lbl_canvas_meta"))) {
        std::wostringstream text;
        text << _model.document().cols() << L" × "
             << _model.document().rows() << L" cells  ·  "
             << _model.document().tileWidth() << L" × "
             << _model.document().tileHeight() << L" px";
        label->setText(text.str());
    }
    if (auto* label = dynamic_cast<ayt::ui::TextLabel*>(
            _ui->findById("lbl_selected_summary"))) {
        switch (_model.tool()) {
        case PaintTool::Selection:
            if (_model.selection().valid) {
                label->setText(L"MODE: SELECT  ·  "
                    + std::to_wstring(_model.selection().width()) + L" × "
                    + std::to_wstring(_model.selection().height()));
            } else {
                label->setText(L"MODE: SELECT  ·  DRAG A REGION");
            }
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::Pencil:
            label->setText(L"MODE: PENCIL  ·  Tile "
                + std::to_wstring(_model.selectedTileId()));
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::Eraser:
            label->setText(L"MODE: ERASER  ·  CLEARS CELLS");
            label->setStyleId("__tme_mode_danger");
            break;
        case PaintTool::FloodFill:
            label->setText(L"MODE: FILL  ·  Tile "
                + std::to_wstring(_model.selectedTileId()));
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::Rectangle:
            label->setText(L"MODE: RECTANGLE  ·  Tile "
                + std::to_wstring(_model.selectedTileId()));
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::RectangleOutline:
            label->setText(L"MODE: OUTLINE  ·  Tile "
                + std::to_wstring(_model.selectedTileId()));
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::Line:
            label->setText(L"MODE: LINE  ·  Tile "
                + std::to_wstring(_model.selectedTileId()));
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::Terrain:
            label->setText(L"MODE: TERRAIN  ·  Terrain "
                + std::to_wstring(_model.selectedTerrainId()));
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::TerrainFill:
            label->setText(L"MODE: TERRAIN FILL  ·  Terrain "
                + std::to_wstring(_model.selectedTerrainId()));
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::TerrainRectangle:
            label->setText(L"MODE: TERRAIN RECTANGLE  ·  Terrain "
                + std::to_wstring(_model.selectedTerrainId()));
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::TerrainRectangleOutline:
            label->setText(L"MODE: TERRAIN OUTLINE  ·  Terrain "
                + std::to_wstring(_model.selectedTerrainId()));
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::TerrainLine:
            label->setText(L"MODE: TERRAIN LINE  ·  Terrain "
                + std::to_wstring(_model.selectedTerrainId()));
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::Stamp:
            label->setText(L"MODE: STAMP  ·  Stamp "
                + std::to_wstring(_model.selectedStampId()));
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::Shadow:
            label->setText(L"MODE: SHADOW  ·  "
                + shadowBrushLabel(_model.selectedShadowMask()));
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::ShadowFill:
            label->setText(L"MODE: SHADOW FILL  ·  "
                + shadowBrushLabel(_model.selectedShadowMask()));
            label->setStyleId("__tme_mode");
            break;
        case PaintTool::ShadowRectangle:
            label->setText(L"MODE: SHADOW RECTANGLE  ·  "
                + shadowBrushLabel(_model.selectedShadowMask()));
            label->setStyleId("__tme_mode");
            break;
        }
    }
}

void TilemapEditorSession::refreshPalettePresentation()
{
    if (_palette == nullptr) {
        return;
    }
    _palette->setCellBinder([this](
        ayt::ui::TileCell& cell, int index, const std::wstring&) {
        if (index < 0) {
            return;
        }
        if (index >= static_cast<int>(_visibleTileIds.size())) {
            return;
        }
        const uint32_t tileId = _visibleTileIds[index];
        const TileAssetEntry* asset = _model.document().tileAsset(tileId);
        cell.setText(asset == nullptr
            ? L"Tile " + std::to_wstring(tileId)
            : wideUtf8(asset->name));
        cell.setSecondaryText(
            L"ID " + std::to_wstring(tileId));
        const ayt::math::FVector4 accent =
            asset != nullptr && asset->atlasId != 0u
            ? ayt::math::FVector4{0.30f, 0.58f, 0.88f, 1.0f}
            : placeholderTileColor(tileId);
        cell.setAccentColor(accent);
        cell.setInfoStrip(asset != nullptr && asset->atlasId != 0u
                              ? L"Image" : L"Tile", accent,
                          {1.0f, 1.0f, 1.0f, 1.0f});

        bool hasImportedThumbnail = false;
        if (asset != nullptr && asset->atlasId != 0u) {
            const TileAtlasSource* atlas =
                _model.document().tileAtlas(asset->atlasId);
            const auto texture = _atlasTextures.find(asset->atlasId);
            if (atlas != nullptr && atlas->imageWidth != 0u
                && atlas->imageHeight != 0u
                && texture != _atlasTextures.end()
                && texture->second.isValid()) {
                cell.setThumbnail(texture->second);
                cell.setThumbnailUV(atlasTileUv(*asset, *atlas));
                hasImportedThumbnail = true;
            }
        }
        if (!hasImportedThumbnail && _paletteTexture.isValid()) {
            constexpr float grid = 16.0f;
            constexpr float inset = 0.10f;
            const uint32_t previewIndex = tileId % 256u;
            const float col = static_cast<float>(previewIndex % 16u);
            const float row = static_cast<float>(previewIndex / 16u);
            cell.setThumbnail(_paletteTexture);
            cell.setThumbnailUV({
                (col + inset) / grid, (row + inset) / grid,
                (col + 1.0f - inset) / grid,
                (row + 1.0f - inset) / grid});
        } else if (!hasImportedThumbnail) {
            cell.clearThumbnail();
        }

        std::wstring badge;
        if (_model.document().collisionFlagsFor(tileId) != 0u) {
            badge = L"C";
        }
        if (_model.document().animations().contains(tileId)) {
            badge += badge.empty() ? L"A" : L"+A";
        }
        cell.setBadgeText(badge);
        cell.setCornerMarkerVisible(
            _model.document().animations().contains(tileId));
        cell.setCornerMarkerColor({1.0f, 0.68f, 0.18f, 1.0f});
    });
}

void TilemapEditorSession::syncLayers()
{
    if (_layerList == nullptr) {
        return;
    }
    std::vector<std::wstring> items;
    items.reserve(_model.document().layerCount());
    for (size_t i = 0u; i < _model.document().layerCount(); ++i) {
        const TilemapLayer& layer = _model.document().layers()[i];
        std::wostringstream label;
        label << (layer.visible ? L"[on]  " : L"[off] ")
              << (i + 1u) << L"  " << wideUtf8(layer.name);
        items.push_back(label.str());
    }
    _updatingLayers = true;
    _layerList->setItems(items);
    _layerList->setSelectedIndex(static_cast<int>(
        _model.document().activeLayerIndex()));
    _updatingLayers = false;
    if (auto* input = dynamic_cast<ayt::ui::TextInput*>(
            _ui->findById("prop_layer_name"))) {
        input->setText(wideUtf8(_model.document().layers()[
            _model.document().activeLayerIndex()].name));
    }
}

void TilemapEditorSession::addLayer()
{
    std::string name;
    if (auto* input = dynamic_cast<ayt::ui::TextInput*>(
            _ui->findById("prop_layer_name"))) {
        name = utf8(input->getText());
    }
    if (_model.addLayer(std::move(name))) {
        syncAll();
        setStatus(L"Layer added");
    } else {
        setStatus(L"Layer name must be unique");
    }
}

void TilemapEditorSession::renameLayer()
{
    auto* input = dynamic_cast<ayt::ui::TextInput*>(
        _ui->findById("prop_layer_name"));
    if (input != nullptr && _model.renameLayer(
            _model.document().activeLayerIndex(), utf8(input->getText()))) {
        syncAll();
        setStatus(L"Layer renamed");
    } else {
        setStatus(L"Layer name must be non-empty and unique");
    }
}

void TilemapEditorSession::addAssetFolder()
{
    auto* input = dynamic_cast<ayt::ui::TextInput*>(
        _ui->findById("prop_asset_folder"));
    if (input == nullptr || input->getText().empty()) {
        setStatus(L"Enter a folder name");
        return;
    }
    std::string requested = utf8(input->getText());
    if (requested.rfind("Tiles", 0u) != 0u) {
        requested = _currentAssetFolder + "/" + requested;
    }
    requested = TilemapDocument::normalizeAssetFolder(std::move(requested));
    if (_model.addAssetFolder(requested)) {
        _currentAssetFolder = requested;
        input->setText(L"");
        syncAll();
        setStatus(L"Virtual tile folder added");
    } else {
        setStatus(L"That virtual folder already exists");
    }
}

void TilemapEditorSession::moveSelectedTileToCurrentFolder()
{
    const uint32_t tileId = _model.selectedTileId();
    if (_model.moveTileAsset(tileId, _currentAssetFolder)) {
        syncAll();
        setStatus(L"Tile moved to " + wideUtf8(_currentAssetFolder));
    } else {
        setStatus(L"Tile is already in this folder");
    }
}

void TilemapEditorSession::setStatus(const std::wstring& text)
{
    if (_status != nullptr) _status->setText(text);
}

void TilemapEditorSession::refreshTitle()
{
    if (!_titleUpdater) return;
    std::wstring title = L"AY2D Tilemap Editor";
    if (!_model.document().path().empty()) {
        title += L" — ";
        const auto name = std::filesystem::u8path(
            _model.document().path()).filename().generic_u8string();
        title += wideUtf8({name.begin(), name.end()});
    }
    if (_model.dirty()) title += L" *";
    _titleUpdater(title);
}

bool TilemapEditorSession::focusedTextInput() const
{
    return _ui != nullptr && _ui->getFocusedWidget() != nullptr
        && _ui->getFocusedWidget()->isTextEditingWidget();
}

bool TilemapEditorSession::confirmDiscardIfDirty() const
{
    return !_model.dirty() || !_discardConfirmation || _discardConfirmation();
}

bool TilemapEditorSession::requestClose() const
{
    return confirmDiscardIfDirty();
}

bool TilemapEditorSession::onKeyDown(int keyCode)
{
    if (keyCode == ayt::ui::UIKey_Control) {
        _ctrlDown = true;
        return false;
    }
    if (keyCode == ayt::ui::UIKey_Shift) {
        _shiftDown = true;
        return false;
    }
    if (_ctrlDown && keyCode == ayt::ui::UIKey_S) {
        _deferred = DeferredAction::Save;
        return true;
    }
    if (focusedTextInput()) return false;
    if (keyCode == ayt::ui::UIKey_Space) {
        _spaceDown = true;
        if (_canvas != nullptr) _canvas->setSpacePan(true);
        setStatus(L"Pan mode — drag the canvas");
        return true;
    }
    if (_ctrlDown && _shiftDown && keyCode == ayt::ui::UIKey_Z) {
        if (_model.redo()) {
            syncAll();
            setStatus(L"Redid last change");
        } else {
            setStatus(L"Nothing to redo");
        }
        return true;
    }
    if (_ctrlDown && keyCode == ayt::ui::UIKey_Z) {
        if (_model.undo()) {
            syncAll();
            setStatus(L"Undid last change");
        } else {
            setStatus(L"Nothing to undo");
        }
        return true;
    }
    if (_ctrlDown && keyCode == ayt::ui::UIKey_Y) {
        if (_model.redo()) {
            syncAll();
            setStatus(L"Redid last change");
        } else {
            setStatus(L"Nothing to redo");
        }
        return true;
    }
    if (_ctrlDown && keyCode == ayt::ui::UIKey_C) {
        setStatus(_model.copySelection() ? L"Selection copied"
                                         : L"Nothing selected");
        return true;
    }
    if (_ctrlDown && keyCode == ayt::ui::UIKey_X) {
        const bool changed = _model.cutSelection();
        if (changed) syncAll();
        setStatus(changed ? L"Selection cut" : L"Nothing selected");
        return true;
    }
    if (_ctrlDown && keyCode == ayt::ui::UIKey_V) {
        const bool changed = _model.pasteSelection();
        if (changed) syncAll();
        setStatus(changed ? L"Selection pasted"
                          : L"Clipboard is empty or does not fit");
        return true;
    }
    if (keyCode == ayt::ui::UIKey_Delete) {
        const bool changed = _model.deleteSelection();
        if (changed) syncAll();
        setStatus(changed ? L"Selection deleted" : L"Nothing selected");
        return true;
    }
    int moveX = 0;
    int moveY = 0;
    if (keyCode == ayt::ui::UIKey_Left) moveX = -1;
    if (keyCode == ayt::ui::UIKey_Right) moveX = 1;
    if (keyCode == ayt::ui::UIKey_Down) moveY = -1;
    if (keyCode == ayt::ui::UIKey_Up) moveY = 1;
    if (moveX != 0 || moveY != 0) {
        const bool changed = _model.moveSelection(moveX, moveY);
        if (changed) syncAll();
        return _model.selection().valid;
    }
    if (keyCode == ayt::ui::UIKey_M) {
        setTool(PaintTool::Selection);
        return true;
    }
    if (keyCode == ayt::ui::UIKey_Delete) {
        const bool changed = _model.deleteSelection();
        if (changed) syncAll();
        setStatus(changed ? L"Selection deleted" : L"Nothing selected");
        return true;
    }
    if (keyCode == ayt::ui::UIKey_Left
        || keyCode == ayt::ui::UIKey_Right
        || keyCode == ayt::ui::UIKey_Up
        || keyCode == ayt::ui::UIKey_Down) {
        const int dx = keyCode == ayt::ui::UIKey_Left ? -1
            : keyCode == ayt::ui::UIKey_Right ? 1 : 0;
        const int dy = keyCode == ayt::ui::UIKey_Down ? -1
            : keyCode == ayt::ui::UIKey_Up ? 1 : 0;
        const bool changed = _model.moveSelection(dx, dy);
        if (changed) syncAll();
        return true;
    }
    if (keyCode == ayt::ui::UIKey_M) {
        setTool(PaintTool::Selection);
        return true;
    }
    if (keyCode == ayt::ui::UIKey_P) {
        setTool(PaintTool::Pencil);
        return true;
    }
    if (keyCode == ayt::ui::UIKey_E) {
        setTool(PaintTool::Eraser);
        return true;
    }
    if (keyCode == ayt::ui::UIKey_F) {
        setTool(PaintTool::FloodFill);
        return true;
    }
    if (keyCode == ayt::ui::UIKey_R) {
        setTool(_shiftDown ? PaintTool::TerrainRectangle
                           : PaintTool::Rectangle);
        return true;
    }
    if (keyCode == ayt::ui::UIKey_O) {
        setTool(_shiftDown ? PaintTool::TerrainRectangleOutline
                           : PaintTool::RectangleOutline);
        return true;
    }
    if (keyCode == ayt::ui::UIKey_L) {
        setTool(_shiftDown ? PaintTool::TerrainLine : PaintTool::Line);
        return true;
    }
    if (keyCode == ayt::ui::UIKey_T) {
        if (_model.document().terrainDefinition(
                _model.selectedTerrainId()) != nullptr) {
            setTool(_shiftDown ? PaintTool::TerrainFill
                               : PaintTool::Terrain);
        } else {
            setStatus(L"Create or select a terrain rule first");
        }
        return true;
    }
    if (keyCode == ayt::ui::UIKey_H) {
        _model.setSelectedShadowMask(
            _shiftDown ? ShadowMask_None : ShadowMask_All);
        setTool(PaintTool::Shadow);
        return true;
    }
    if (keyCode == ayt::ui::UIKey_Home) {
        _canvas->frameDocument();
        return true;
    }
    return false;
}

void TilemapEditorSession::onKeyUp(int keyCode)
{
    if (keyCode == ayt::ui::UIKey_Control) _ctrlDown = false;
    if (keyCode == ayt::ui::UIKey_Shift) _shiftDown = false;
    if (keyCode == ayt::ui::UIKey_Space) {
        _spaceDown = false;
        if (_canvas != nullptr) _canvas->setSpacePan(false);
    }
}

uint32_t TilemapEditorSession::readUInt(const char* id,
                                        uint32_t fallback) const
{
    const auto* input = dynamic_cast<ayt::ui::TextInput*>(_ui->findById(id));
    if (input == nullptr || input->getText().empty()) return fallback;
    try {
        size_t read = 0u;
        const unsigned long value = std::stoul(input->getText(), &read, 0);
        return read == input->getText().size()
            ? static_cast<uint32_t>(value) : fallback;
    } catch (...) {
        return fallback;
    }
}

void TilemapEditorSession::writeUInt(const char* id, uint32_t value)
{
    if (auto* input = dynamic_cast<ayt::ui::TextInput*>(_ui->findById(id))) {
        input->setText(std::to_wstring(value));
    }
}

} // namespace ayt::ay2d::editor

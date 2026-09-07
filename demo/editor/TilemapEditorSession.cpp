#include "TilemapEditorSession.h"

#include "TilemapCanvas.h"

#include <AYUI/Button.h>
#include <AYUI/Panel.h>
#include <AYUI/TextInput.h>
#include <AYUI/TextLabel.h>
#include <AYUI/TileView.h>
#include <AYUI/UIKeyCode.h>
#include <AYUI/Widget.h>

#include <algorithm>
#include <filesystem>
#include <sstream>
#include <utility>
#include <vector>

namespace ayt::ay2d::editor {
namespace {

std::wstring widenAscii(const std::string& text)
{
    return {text.begin(), text.end()};
}

} // namespace

TilemapEditorSession::~TilemapEditorSession()
{
    detach();
}

bool TilemapEditorSession::attach(ayt::ui::UIManager& ui)
{
    detach();
    _ui = &ui;
    auto* host = dynamic_cast<ayt::ui::Panel*>(ui.findById("canvas_host"));
    if (host == nullptr) {
        _ui = nullptr;
        return false;
    }
    _canvas = new TilemapCanvas(_model);
    host->addChild(_canvas);
    _canvas->setOnEdited([this]() { syncAll(); });
    _canvas->setOnHoverChanged([this](TileCell cell) {
        if (cell.x < 0 || cell.y < 0
            || static_cast<uint32_t>(cell.x) >= _model.document().cols()
            || static_cast<uint32_t>(cell.y) >= _model.document().rows()) {
            setStatus(L"Ready — LMB paint | RMB pick | MMB pan | Wheel zoom");
            return;
        }
        std::wostringstream out;
        out << L"Cell " << cell.x << L", " << cell.y << L"  Tile "
            << _model.document().tileAt(static_cast<uint32_t>(cell.x),
                                        static_cast<uint32_t>(cell.y));
        setStatus(out.str());
    });
    _canvas->setOnTilePicked([this](uint32_t tileId) { selectTile(tileId); });
    wireChrome();
    syncAll();
    _canvas->frameDocument();
    setStatus(L"Ready — LMB paint | RMB pick | MMB pan | Wheel zoom");
    return true;
}

void TilemapEditorSession::detach()
{
    if (_canvas != nullptr) {
        ayt::ui::destroyWidgetTree(_canvas);
    }
    _canvas = nullptr;
    _status = nullptr;
    _palette = nullptr;
    _ui = nullptr;
    _deferred = DeferredAction::None;
    _ctrlDown = false;
}

void TilemapEditorSession::wireChrome()
{
    auto bind = [this](const char* id, std::function<void()> callback) {
        if (auto* button = dynamic_cast<ayt::ui::Button*>(_ui->findById(id))) {
            button->setOnClicked(std::move(callback));
        }
    };
    bind("btn_new", [this]() { newFromFields(); });
    bind("btn_open", [this]() { _deferred = DeferredAction::Open; });
    bind("btn_save", [this]() { _deferred = DeferredAction::Save; });
    bind("btn_save_as", [this]() { _deferred = DeferredAction::SaveAs; });
    bind("btn_undo", [this]() {
        if (_model.undo()) syncAll();
    });
    bind("btn_redo", [this]() {
        if (_model.redo()) syncAll();
    });
    bind("btn_pencil", [this]() { setTool(PaintTool::Pencil); });
    bind("btn_eraser", [this]() { setTool(PaintTool::Eraser); });
    bind("btn_fill", [this]() { setTool(PaintTool::FloodFill); });
    bind("btn_frame", [this]() { _canvas->frameDocument(); });
    bind("btn_grid", [this]() {
        _canvas->setShowGrid(!_canvas->showGrid());
        setStatus(_canvas->showGrid() ? L"Grid shown" : L"Grid hidden");
    });
    bind("btn_collision_view", [this]() {
        _canvas->setShowCollision(!_canvas->showCollision());
        setStatus(_canvas->showCollision()
            ? L"Collision overlay shown" : L"Collision overlay hidden");
    });
    bind("btn_apply_map", [this]() { applyMapSettings(); });
    bind("btn_select_tile", [this]() {
        selectTile(readUInt("prop_selected", _model.selectedTileId()));
    });
    bind("btn_apply_collision", [this]() { applyCollision(); });
    bind("btn_apply_animation", [this]() { applyAnimation(); });

    _status = dynamic_cast<ayt::ui::TextLabel*>(_ui->findById("lbl_status"));
    _palette = dynamic_cast<ayt::ui::TileView*>(_ui->findById("tile_palette"));
    if (_palette != nullptr) {
        std::vector<std::wstring> items;
        items.reserve(256u);
        for (uint32_t i = 0; i < 256u; ++i) {
            items.push_back(L"Tile " + std::to_wstring(i));
        }
        _palette->setTileSize({72.0f, 58.0f});
        _palette->setLabelHeight(24.0f);
        _palette->setItems(items);
        _palette->setSelectedIndex(static_cast<int>(_model.selectedTileId()));
        _palette->setOnSelectionChanged([this](int index) {
            if (index >= 0) {
                selectTile(static_cast<uint32_t>(index));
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
    setStatus(L"Opened " + widenAscii(std::filesystem::path(path).filename().string()));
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
    setStatus(L"Saved " + widenAscii(std::filesystem::path(path).filename().string()));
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

void TilemapEditorSession::applyCollision()
{
    const uint32_t tileId = _model.selectedTileId();
    _model.setCollisionFlags(tileId, readUInt("prop_collision", 0u));
    syncAll();
    setStatus(L"Collision flags updated for tile " + std::to_wstring(tileId));
}

void TilemapEditorSession::applyAnimation()
{
    auto* input = dynamic_cast<ayt::ui::TextInput*>(
        _ui->findById("prop_animation"));
    if (input == nullptr) return;
    bool valid = false;
    std::vector<TileAnimationFrame> frames = readAnimationFrames(
        input->getText(), valid);
    if (!valid) {
        setStatus(L"Animation format: tile:ms, tile:ms (empty clears)");
        return;
    }
    const uint32_t tileId = _model.selectedTileId();
    _model.setAnimation(tileId, std::move(frames));
    syncAll();
    setStatus(L"Animation updated for tile " + std::to_wstring(tileId));
}

void TilemapEditorSession::setTool(PaintTool tool)
{
    _model.setTool(tool);
    switch (tool) {
    case PaintTool::Pencil: setStatus(L"Tool: Pencil (P)"); break;
    case PaintTool::Eraser: setStatus(L"Tool: Eraser (E)"); break;
    case PaintTool::FloodFill: setStatus(L"Tool: Flood fill (F)"); break;
    }
}

void TilemapEditorSession::selectTile(uint32_t tileId)
{
    _model.setSelectedTileId(tileId);
    if (_palette != nullptr && tileId < _palette->getItemCount()) {
        _palette->setSelectedIndex(static_cast<int>(tileId));
    }
    writeUInt("prop_selected", tileId);
    syncMetadataFields();
    setStatus(L"Selected tile " + std::to_wstring(tileId));
}

void TilemapEditorSession::syncAll()
{
    syncMapFields();
    writeUInt("prop_selected", _model.selectedTileId());
    syncMetadataFields();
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
}

void TilemapEditorSession::syncMetadataFields()
{
    writeUInt("prop_collision",
              _model.document().collisionFlagsFor(_model.selectedTileId()));
    if (auto* input = dynamic_cast<ayt::ui::TextInput*>(
            _ui->findById("prop_animation"))) {
        input->setText(animationText(_model.selectedTileId()));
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
        title += widenAscii(std::filesystem::path(
            _model.document().path()).filename().string());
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
    if (_ctrlDown && keyCode == ayt::ui::UIKey_S) {
        _deferred = DeferredAction::Save;
        return true;
    }
    if (focusedTextInput()) return false;
    if (_ctrlDown && keyCode == ayt::ui::UIKey_Z) {
        if (_model.undo()) syncAll();
        return true;
    }
    if (_ctrlDown && keyCode == ayt::ui::UIKey_Y) {
        if (_model.redo()) syncAll();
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
    if (keyCode == ayt::ui::UIKey_Home) {
        _canvas->frameDocument();
        return true;
    }
    return false;
}

void TilemapEditorSession::onKeyUp(int keyCode)
{
    if (keyCode == ayt::ui::UIKey_Control) _ctrlDown = false;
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

std::vector<TileAnimationFrame> TilemapEditorSession::readAnimationFrames(
    const std::wstring& text, bool& valid) const
{
    valid = true;
    std::vector<TileAnimationFrame> frames;
    if (text.empty()) return frames;
    std::wstringstream stream(text);
    std::wstring token;
    while (std::getline(stream, token, L',')) {
        const size_t colon = token.find(L':');
        if (colon == std::wstring::npos) {
            valid = false;
            return {};
        }
        try {
            const uint32_t tileId = static_cast<uint32_t>(
                std::stoul(token.substr(0, colon)));
            const uint32_t duration = static_cast<uint32_t>(
                std::stoul(token.substr(colon + 1u)));
            if (duration == 0u) {
                valid = false;
                return {};
            }
            frames.push_back({tileId, duration});
        } catch (...) {
            valid = false;
            return {};
        }
    }
    return frames;
}

std::wstring TilemapEditorSession::animationText(uint32_t tileId) const
{
    const auto it = _model.document().animations().find(tileId);
    if (it == _model.document().animations().end()) return {};
    std::wostringstream out;
    for (size_t i = 0; i < it->second.size(); ++i) {
        if (i > 0u) out << L", ";
        out << it->second[i].tileId << L":" << it->second[i].durationMs;
    }
    return out.str();
}

} // namespace ayt::ay2d::editor

#pragma once

#include <AY2DEditor/TilemapEditorModel.h>
#include <AYUI/UIManager.h>

#include <functional>
#include <string>

namespace ayt::ui {
class Button;
class TextInput;
class TextLabel;
class TileView;
}

namespace ayt::ay2d::editor {

class TilemapCanvas;

class TilemapEditorSession {
public:
    using PathPicker = std::function<std::string()>;
    using TitleUpdater = std::function<void(const std::wstring&)>;
    using DiscardConfirmation = std::function<bool()>;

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

    bool open(const std::string& path);
    bool save();
    bool saveAs(const std::string& path);
    bool requestClose() const;
    bool onKeyDown(int keyCode);
    void onKeyUp(int keyCode);

private:
    enum class DeferredAction { None, Open, Save, SaveAs };

    void wireChrome();
    void newFromFields();
    void applyMapSettings();
    void applyCollision();
    void applyAnimation();
    void setTool(PaintTool tool);
    void selectTile(uint32_t tileId);
    void syncAll();
    void syncMapFields();
    void syncMetadataFields();
    void setStatus(const std::wstring& text);
    void refreshTitle();
    bool focusedTextInput() const;
    bool confirmDiscardIfDirty() const;

    [[nodiscard]] uint32_t readUInt(const char* id, uint32_t fallback) const;
    void writeUInt(const char* id, uint32_t value);
    [[nodiscard]] std::vector<TileAnimationFrame> readAnimationFrames(
        const std::wstring& text, bool& valid) const;
    [[nodiscard]] std::wstring animationText(uint32_t tileId) const;

    ayt::ui::UIManager* _ui = nullptr;
    TilemapEditorModel _model;
    TilemapCanvas* _canvas = nullptr;
    ayt::ui::TextLabel* _status = nullptr;
    ayt::ui::TileView* _palette = nullptr;
    PathPicker _openPicker;
    PathPicker _savePicker;
    TitleUpdater _titleUpdater;
    DiscardConfirmation _discardConfirmation;
    DeferredAction _deferred = DeferredAction::None;
    bool _ctrlDown = false;
};

} // namespace ayt::ay2d::editor

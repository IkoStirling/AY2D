#pragma once

#include <AY2DEditor/TilemapEditorModel.h>
#include <AY2DEditor/Viewport2DModel.h>
#include <AYUI/Widget.h>

#include <functional>

namespace ayt::ay2d::editor {

class TilemapCanvas final : public ayt::ui::Widget {
public:
    explicit TilemapCanvas(TilemapEditorModel& model);

    void frameDocument();
    void setShowGrid(bool show) { _showGrid = show; markDirty(); }
    bool showGrid() const noexcept { return _showGrid; }
    void setShowCollision(bool show) { _showCollision = show; markDirty(); }
    bool showCollision() const noexcept { return _showCollision; }

    void setOnEdited(std::function<void()> callback) {
        _onEdited = std::move(callback);
    }
    void setOnHoverChanged(std::function<void(TileCell)> callback) {
        _onHoverChanged = std::move(callback);
    }
    void setOnTilePicked(std::function<void(uint32_t)> callback) {
        _onTilePicked = std::move(callback);
    }

    bool onMouseMove(const ayt::ui::UIMouseEvent& event) override;
    bool onMouseButtonDown(const ayt::ui::UIMouseEvent& event) override;
    bool onMouseButtonUp(const ayt::ui::UIMouseEvent& event) override;
    bool onMouseWheel(const ayt::ui::UIMouseWheelEvent& event) override;
    void onMouseLeave() override;
    ayt::ui::UiCursorHint getCursorHint() const override;
    void tick(float dt) override;

protected:
    void onRender(ayt::ui::IRenderBackend& renderer) override;

private:
    [[nodiscard]] ayt::math::FVector2 localPoint(
        ayt::math::FVector2 worldPoint) const;
    [[nodiscard]] TileCell cellAt(ayt::math::FVector2 worldPoint) const;
    [[nodiscard]] bool isInDocument(TileCell cell) const noexcept;
    void applyCell(TileCell cell);
    void updateHover(ayt::math::FVector2 worldPoint);
    static ayt::math::FVector4 tileColor(uint32_t tileId);

    TilemapEditorModel& _model;
    Viewport2DModel _viewport;
    bool _cameraInitialized = false;
    bool _showGrid = true;
    bool _showCollision = true;
    bool _drawing = false;
    bool _panning = false;
    TileCell _hover{-1, -1};
    TileCell _lastPainted{-1, -1};
    ayt::math::FVector2 _lastPointer{0.0f, 0.0f};
    ayt::math::FVector2 _lastCanvasSize{0.0f, 0.0f};
    std::function<void()> _onEdited;
    std::function<void(TileCell)> _onHoverChanged;
    std::function<void(uint32_t)> _onTilePicked;
};

} // namespace ayt::ay2d::editor

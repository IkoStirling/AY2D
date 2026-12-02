#pragma once

#include <AY2DEditor/TilemapPreviewClock.h>

#include <AY2DEditor/TilemapEditorModel.h>
#include <AY2DEditor/Viewport2DModel.h>
#include <AYUI/ImageTexture.h>
#include <AYUI/Widget.h>

#include <functional>
#include <map>

namespace ayt::ay2d::editor {

class TilemapCanvas final : public ayt::ui::Widget {
public:
    explicit TilemapCanvas(TilemapEditorModel& model);

    void frameDocument();
    void setShowGrid(bool show) { _showGrid = show; markDirty(); }
    bool showGrid() const noexcept { return _showGrid; }
    void setShowCollision(bool show) { _showCollision = show; markDirty(); }
    bool showCollision() const noexcept { return _showCollision; }
    void setShowShadows(bool show) { _showShadows = show; markDirty(); }
    bool showShadows() const noexcept { return _showShadows; }
    void setAnimationPreviewEnabled(bool enabled) {
        _animationPreviewEnabled = enabled;
        markDirty();
    }
    bool animationPreviewEnabled() const noexcept {
        return _animationPreviewEnabled;
    }
    void setAtlasTextures(const std::map<uint32_t,
                          ayt::ui::ImageTextureHandle>* textures) {
        _atlasTextures = textures;
        markDirty();
    }
    void setSpacePan(bool enabled) { _spacePan = enabled; markDirty(); }
    bool spacePan() const noexcept { return _spacePan; }
    void beginColorSample() { _colorSampling = true; markDirty(); }
    void cancelColorSample() { _colorSampling = false; markDirty(); }

    void setOnEdited(std::function<void()> callback) {
        _onEdited = std::move(callback);
    }
    void setOnHoverChanged(std::function<void(TileCell)> callback) {
        _onHoverChanged = std::move(callback);
    }
    void setOnTilePicked(std::function<void(uint32_t)> callback) {
        _onTilePicked = std::move(callback);
    }
    void setOnShadowMaskPicked(std::function<void(uint8_t)> callback) {
        _onShadowMaskPicked = std::move(callback);
    }
    void setOnViewChanged(std::function<void(float)> callback) {
        _onViewChanged = std::move(callback);
    }
    void setOnColorSampled(
        std::function<void(const ayt::math::FVector4&)> callback) {
        _onColorSampled = std::move(callback);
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
    [[nodiscard]] TileCell clampToDocument(TileCell cell) const noexcept;
    void applyCell(TileCell cell);
    void applyStrokeSegment(TileCell from, TileCell to);
    void updateHover(ayt::math::FVector2 worldPoint);
    void notifyViewChanged();
    [[nodiscard]] uint32_t visibleTileAt(TileCell cell) const noexcept;
    [[nodiscard]] uint32_t displayedTileId(uint32_t tileId) const noexcept;
    [[nodiscard]] bool tileTextureVisual(
        uint32_t tileId, ayt::ui::ImageTextureHandle& texture,
        ayt::math::FRectangle& uv) const noexcept;

    TilemapEditorModel& _model;
    Viewport2DModel _viewport;
    bool _cameraInitialized = false;
    bool _showGrid = true;
    bool _showCollision = true;
    bool _showShadows = true;
    bool _animationPreviewEnabled = true;
    TilemapPreviewClock _animationClock;
    const std::map<uint32_t, ayt::ui::ImageTextureHandle>* _atlasTextures =
        nullptr;
    bool _drawing = false;
    bool _panning = false;
    bool _spacePan = false;
    bool _colorSampling = false;
    int _panButton = -1;
    bool _rectangleDrawing = false;
    bool _lineDrawing = false;
    bool _selectionDrawing = false;
    bool _selectionMoving = false;
    TileCell _hover{-1, -1};
    TileCell _lastPainted{-1, -1};
    TileCell _rectangleStart{-1, -1};
    TileCell _rectangleCurrent{-1, -1};
    TileCell _lineStart{-1, -1};
    TileCell _lineCurrent{-1, -1};
    TileCell _selectionStart{-1, -1};
    TileCell _selectionCurrent{-1, -1};
    ayt::math::FVector2 _lastPointer{0.0f, 0.0f};
    ayt::math::FVector2 _lastCanvasSize{0.0f, 0.0f};
    std::function<void()> _onEdited;
    std::function<void(TileCell)> _onHoverChanged;
    std::function<void(uint32_t)> _onTilePicked;
    std::function<void(uint8_t)> _onShadowMaskPicked;
    std::function<void(float)> _onViewChanged;
    std::function<void(const ayt::math::FVector4&)> _onColorSampled;
};

} // namespace ayt::ay2d::editor

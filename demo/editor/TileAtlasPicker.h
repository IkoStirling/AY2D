#pragma once

#include <AY2DEditor/TilemapDocument.h>
#include <AYUI/ImageTexture.h>
#include <AYUI/Widget.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ayt::ay2d::editor {

// Source-space atlas browser. Unlike the generic TileView, this deliberately
// keeps transparent cells and the original sheet layout so spatial memory is
// useful while authoring maps.
class TileAtlasPicker final : public ayt::ui::Widget {
public:
    struct Cell {
        uint32_t tileId = 0u;
        uint32_t sourceX = 0u;
        uint32_t sourceY = 0u;
        uint32_t sourceWidth = 0u;
        uint32_t sourceHeight = 0u;

        bool operator==(const Cell&) const = default;
    };

    void setAtlas(const ayt::ui::ImageTextureHandle& texture,
                  const TileAtlasSource& source,
                  std::vector<Cell> cells);
    void clearAtlas();
    void setSelectedTileId(uint32_t tileId);
    void frameAtlas();
    void setOnTileSelected(std::function<void(uint32_t)> callback) {
        _onTileSelected = std::move(callback);
    }
    void setOnStatus(std::function<void(const std::wstring&)> callback) {
        _onStatus = std::move(callback);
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
    struct GridCell {
        int column = -1;
        int row = -1;
        int cellIndex = -1;
        const Cell* imported = nullptr;

        [[nodiscard]] bool valid() const noexcept {
            return (column >= 0 && row >= 0) || cellIndex >= 0;
        }
    };

    [[nodiscard]] ayt::math::FRectangle imageRect() const noexcept;
    [[nodiscard]] ayt::math::FRectangle gridCellRect(
        int column, int row) const noexcept;
    [[nodiscard]] ayt::math::FRectangle sourceCellRect(
        const Cell& cell) const noexcept;
    [[nodiscard]] GridCell hitGrid(
        ayt::math::FVector2 worldPoint) const noexcept;
    [[nodiscard]] const Cell* importedCell(
        uint32_t sourceX, uint32_t sourceY) const noexcept;
    void updateHover(ayt::math::FVector2 worldPoint);

    ayt::ui::ImageTextureHandle _texture;
    TileAtlasSource _source;
    std::vector<Cell> _cells;
    uint32_t _selectedTileId = 0u;
    float _zoom = 1.0f;
    ayt::math::FVector2 _pan{0.0f, 0.0f};
    ayt::math::FVector2 _lastPointer{0.0f, 0.0f};
    bool _panning = false;
    int _hoverColumn = -1;
    int _hoverRow = -1;
    int _hoverCellIndex = -1;
    std::function<void(uint32_t)> _onTileSelected;
    std::function<void(const std::wstring&)> _onStatus;
};

} // namespace ayt::ay2d::editor

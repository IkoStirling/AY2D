#pragma once

#include <AYUI/ImageTexture.h>
#include <AYUI/Widget.h>

#include <cstdint>

namespace ayt::ay2d::editor {

class TileAtlasImportPreview final : public ayt::ui::Widget {
public:
    void setPreview(const ayt::ui::ImageTextureHandle& texture,
                    uint32_t imageWidth, uint32_t imageHeight,
                    uint32_t tileWidth, uint32_t tileHeight,
                    uint32_t marginX, uint32_t marginY,
                    uint32_t spacingX, uint32_t spacingY,
                    uint32_t columns, uint32_t rows);
    void clearPreview();
    void tick(float dt) override;

protected:
    void onRender(ayt::ui::IRenderBackend& renderer) override;

private:
    ayt::ui::ImageTextureHandle _texture;
    uint32_t _imageWidth = 0u;
    uint32_t _imageHeight = 0u;
    uint32_t _tileWidth = 0u;
    uint32_t _tileHeight = 0u;
    uint32_t _marginX = 0u;
    uint32_t _marginY = 0u;
    uint32_t _spacingX = 0u;
    uint32_t _spacingY = 0u;
    uint32_t _columns = 0u;
    uint32_t _rows = 0u;
};

} // namespace ayt::ay2d::editor

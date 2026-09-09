#pragma once

#include <AY2DEditor/TilemapDocument.h>
#include <AYMath/MathTypes.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ayt::ay2d::editor {

inline ayt::math::FVector4 placeholderTileColor(uint32_t tileId)
{
    if (tileId == 0u) {
        return {0.105f, 0.115f, 0.135f, 1.0f};
    }
    const uint32_t hash = tileId * 2654435761u;
    const float r = 0.26f
        + static_cast<float>(hash & 0xffu) / 255.0f * 0.46f;
    const float g = 0.26f
        + static_cast<float>((hash >> 8u) & 0xffu) / 255.0f * 0.46f;
    const float b = 0.26f
        + static_cast<float>((hash >> 16u) & 0xffu) / 255.0f * 0.46f;
    return {std::min(r, 0.78f), std::min(g, 0.78f),
            std::min(b, 0.78f), 1.0f};
}

inline ayt::math::FVector4 unpackPreviewColor(uint32_t rgba)
{
    return {
        static_cast<float>((rgba >> 24u) & 0xffu) / 255.0f,
        static_cast<float>((rgba >> 16u) & 0xffu) / 255.0f,
        static_cast<float>((rgba >> 8u) & 0xffu) / 255.0f,
        static_cast<float>(rgba & 0xffu) / 255.0f};
}

inline uint32_t packPreviewColor(const ayt::math::FVector4& color)
{
    const auto channel = [](float value) {
        return static_cast<uint32_t>(std::round(
            std::clamp(value, 0.0f, 1.0f) * 255.0f));
    };
    return (channel(color.x) << 24u) | (channel(color.y) << 16u)
        | (channel(color.z) << 8u) | channel(color.w);
}

inline ayt::math::FVector4 tilePreviewColor(const TilemapDocument& document,
                                            uint32_t tileId)
{
    const TileAssetEntry* asset = document.tileAsset(tileId);
    return asset != nullptr && asset->previewRgba != 0u
        ? unpackPreviewColor(asset->previewRgba)
        : placeholderTileColor(tileId);
}

inline ayt::math::FVector4 tileAuthoredTint(const TilemapDocument& document,
                                            uint32_t tileId)
{
    const TileAssetEntry* asset = document.tileAsset(tileId);
    return asset != nullptr
        ? unpackPreviewColor(asset->tintRgba)
        : ayt::math::FVector4{1.0f, 1.0f, 1.0f, 1.0f};
}

// Tint alpha is deliberately treated as strength. This preserves the tile's
// authored transparency while still making the color picker's alpha control
// useful: zero means unchanged and one means the full multiply tint.
inline ayt::math::FVector4 tileRenderTint(const TilemapDocument& document,
                                          uint32_t tileId)
{
    const ayt::math::FVector4 tint = tileAuthoredTint(document, tileId);
    return {
        1.0f + (tint.x - 1.0f) * tint.w,
        1.0f + (tint.y - 1.0f) * tint.w,
        1.0f + (tint.z - 1.0f) * tint.w,
        1.0f};
}

// Sampling exactly on an atlas-cell edge lets bilinear filtering blend the
// neighbouring cell. Moving every edge half a source texel inward addresses
// that without changing the persisted, integer source rectangle.
inline ayt::math::FRectangle atlasTileUv(const TileAssetEntry& asset,
                                         const TileAtlasSource& atlas)
{
    if (atlas.imageWidth == 0u || atlas.imageHeight == 0u
        || asset.sourceWidth == 0u || asset.sourceHeight == 0u) {
        return {};
    }
    const float insetX = asset.sourceWidth > 1u ? 0.5f : 0.0f;
    const float insetY = asset.sourceHeight > 1u ? 0.5f : 0.0f;
    const float width = static_cast<float>(atlas.imageWidth);
    const float height = static_cast<float>(atlas.imageHeight);
    return {
        (static_cast<float>(asset.sourceX) + insetX) / width,
        (static_cast<float>(asset.sourceY) + insetY) / height,
        (static_cast<float>(asset.sourceX + asset.sourceWidth) - insetX)
            / width,
        (static_cast<float>(asset.sourceY + asset.sourceHeight) - insetY)
            / height};
}

} // namespace ayt::ay2d::editor

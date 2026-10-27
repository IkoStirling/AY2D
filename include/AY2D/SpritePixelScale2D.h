#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace ayt::ay2d {

/// Orthographic presentation scale for a logical-canvas sprite. This is a
/// diagnostic, not a pixel-perfect claim: camera/actor subpixel motion,
/// rotation and filtering still affect the final rasterization.
struct SpritePixelScale2D {
    float worldUnitsPerSourcePixel = 0.0f;
    float screenPixelsPerSourcePixel = 0.0f;
    float projectedCanvasHeightPixels = 0.0f;
    bool minified = false;
    /// Zero unless the source texel footprint is within 1/1000 screen pixel
    /// of a positive integer. This says nothing about pixel-grid alignment.
    std::uint32_t nearIntegerMagnification = 0;
};

/// Keep an authored canvas at a chosen world height across redraws. Supply
/// the camera's effective visible vertical world span (including zoom and
/// aspect policy) and the actual render viewport height. Failure preserves
/// out. This does not rescale the gameplay Transform or collision shape.
[[nodiscard]] inline bool evaluateSpritePixelScale2D(
    std::uint32_t sourceCanvasHeight, float targetWorldHeight,
    float visibleWorldHeight, std::uint32_t viewportHeightPx,
    SpritePixelScale2D& out) noexcept {
    if (!sourceCanvasHeight || !viewportHeightPx ||
        !std::isfinite(targetWorldHeight) || targetWorldHeight <= 0.0f ||
        !std::isfinite(visibleWorldHeight) || visibleWorldHeight <= 0.0f)
        return false;
    const double units = double(targetWorldHeight) / sourceCanvasHeight;
    const double canvasPx = double(targetWorldHeight) * viewportHeightPx /
                            visibleWorldHeight;
    const double texelPx = canvasPx / sourceCanvasHeight;
    if (!std::isfinite(units) || !std::isfinite(canvasPx) ||
        !std::isfinite(texelPx) ||
        units > std::numeric_limits<float>::max() ||
        canvasPx > std::numeric_limits<float>::max() ||
        texelPx > std::numeric_limits<float>::max() || texelPx <= 0.0)
        return false;
    SpritePixelScale2D candidate;
    candidate.worldUnitsPerSourcePixel = static_cast<float>(units);
    candidate.projectedCanvasHeightPixels = static_cast<float>(canvasPx);
    candidate.screenPixelsPerSourcePixel = static_cast<float>(texelPx);
    candidate.minified = texelPx < 1.0;
    const double rounded = std::round(texelPx);
    if (rounded >= 1.0 && rounded <= 1024.0 &&
        std::fabs(texelPx - rounded) <= 0.001)
        candidate.nearIntegerMagnification =
            static_cast<std::uint32_t>(rounded);
    out = candidate;
    return true;
}

/// One validated artwork candidate for a shared presentation timeline.
/// Reference canvas heights must describe the same logical actor height.
/// rgba8Bytes is the measured GPU base-level page cost, not PNG file size.
struct SpriteDensityVariant2D {
    std::uint32_t referenceCanvasHeight = 0;
    std::uint64_t rgba8Bytes = 0;
};

struct SpriteDensityChoice2D {
    std::size_t index = 0;
    SpritePixelScale2D pixelScale{};
};

/// Select the highest source density that is not minified and fits the page
/// budget; if all fitting variants are minified, use the lowest source density.
/// Equal-density variants prefer fewer GPU bytes, then input order. This pure
/// helper does not load art or prove clip/route compatibility: validate every
/// candidate with spriteClipArtSwapCompatible2D and route equivalence before
/// offering it, and stage/retire GPU pages at a Host-controlled frame boundary.
/// Failure leaves out unchanged. The caller owns switch hysteresis.
[[nodiscard]] inline bool selectSpriteDensityVariant2D(
    std::span<const SpriteDensityVariant2D> variants,
    float targetWorldHeight, float visibleWorldHeight,
    std::uint32_t viewportHeightPx, std::uint64_t gpuPageBudgetBytes,
    SpriteDensityChoice2D& out) noexcept {
    if (variants.empty() || variants.size() > 64 || !gpuPageBudgetBytes)
        return false;
    for (const auto& variant : variants)
        if (!variant.referenceCanvasHeight || !variant.rgba8Bytes)
            return false;
    bool found = false;
    bool selectedNonMinified = false;
    std::uint32_t selectedHeight = 0;
    std::uint64_t selectedBytes = 0;
    SpriteDensityChoice2D candidate;
    for (std::size_t index = 0; index < variants.size(); ++index) {
        const auto& variant = variants[index];
        SpritePixelScale2D scale;
        if (!evaluateSpritePixelScale2D(
                variant.referenceCanvasHeight, targetWorldHeight,
                visibleWorldHeight, viewportHeightPx, scale))
            return false;
        if (variant.rgba8Bytes > gpuPageBudgetBytes) continue;
        const bool nonMinified = !scale.minified;
        const bool better = !found ||
            (nonMinified && !selectedNonMinified) ||
            (nonMinified == selectedNonMinified &&
             ((nonMinified && variant.referenceCanvasHeight > selectedHeight) ||
              (!nonMinified && variant.referenceCanvasHeight < selectedHeight) ||
              (variant.referenceCanvasHeight == selectedHeight &&
               variant.rgba8Bytes < selectedBytes)));
        if (!better) continue;
        found = true;
        selectedNonMinified = nonMinified;
        selectedHeight = variant.referenceCanvasHeight;
        selectedBytes = variant.rgba8Bytes;
        candidate = {index, scale};
    }
    if (!found) return false;
    out = candidate;
    return true;
}

} // namespace ayt::ay2d

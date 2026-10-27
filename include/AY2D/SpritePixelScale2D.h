#pragma once

#include <cmath>
#include <cstdint>
#include <limits>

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

} // namespace ayt::ay2d

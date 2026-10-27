#pragma once

#include <cmath>
#include <cstdint>

namespace ayt::ay2d {

/// Maps a world-space actor anchor to SpriteComponent::sortingKey within one
/// layer. The axis points toward the back of the view, usually world +Y.
/// Set origin near the visible area and choose a step size for tie resolution.
/// Use the actor's foot/ground anchor, not the trimmed Sprite quad center.
struct SpriteDepthSort2D {
    double originX = 0.0;
    double originY = 0.0;
    double backAxisX = 0.0;
    double backAxisY = 1.0;
    double worldUnitsPerStep = 1.0 / 16.0;
};

/// Quantize along the normalized back axis into the 24-bit Sprite sort field.
/// Lower/nearer anchors get larger keys and draw later within the same layer.
/// Equal quantized depths retain the renderer's stable author order. Failure
/// leaves outKey unchanged; no clamping or wrapping hides a bad coordinate.
[[nodiscard]] inline bool spriteDepthSortingKey2D(
    const SpriteDepthSort2D& settings, double anchorX, double anchorY,
    std::int32_t& outKey) noexcept {
    if (!std::isfinite(anchorX) || !std::isfinite(anchorY) ||
        !std::isfinite(settings.originX) || !std::isfinite(settings.originY) ||
        !std::isfinite(settings.backAxisX) ||
        !std::isfinite(settings.backAxisY) ||
        !std::isfinite(settings.worldUnitsPerStep) ||
        settings.worldUnitsPerStep <= 0.0)
        return false;
    const double axisLength = std::hypot(settings.backAxisX,
                                         settings.backAxisY);
    if (!std::isfinite(axisLength) || axisLength <= 1e-12) return false;
    const double projection =
        ((anchorX - settings.originX) * settings.backAxisX +
         (anchorY - settings.originY) * settings.backAxisY) / axisLength;
    const double steps = projection / settings.worldUnitsPerStep;
    if (!std::isfinite(steps)) return false;
    const double key = 8388608.0 - std::round(steps);
    if (key < 0.0 || key > 16777215.0) return false;
    outKey = static_cast<std::int32_t>(key);
    return true;
}

} // namespace ayt::ay2d

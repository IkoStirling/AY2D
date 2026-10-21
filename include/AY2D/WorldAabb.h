#pragma once
// AY2D/WorldAabb.h — Phase 3F camera world-AABB helper.
//
// design.md §17.4 + R-3F.2: derive the camera's world-space AABB
// from `OrthographicCamera`. The derivation is intentionally
// pure-math (no AYRenderer include). The math is cheap enough
// to keep inline and uses `OrthographicCamera`'s public extent
// calculation.
//
// The AABB encloses the camera's rotated visible rectangle after
// zoom and design-frame aspect adaptation. It may admit extra
// sprites at rotated corners, but must not reject visible ones.
//
// Degenerate dimensions return an empty `FRectangle` (min == max).
// The scene builder also checks them before calling this helper.

#include <cmath>

#include "AYMath/MathTypes.h"  // FRectangle + FVector2

#include "AY2D/OrthographicCamera.h"

namespace ayt::ay2d {

[[nodiscard]] inline ayt::math::FRectangle WorldAabb(
    const OrthographicCamera& cam) noexcept {
    if (cam.viewSize <= 0.0f || cam.viewport.heightPx <= 0
        || cam.viewport.widthPx <= 0) {
        return ayt::math::FRectangle{
            ayt::math::FVector2{0.0f, 0.0f},
            ayt::math::FVector2{0.0f, 0.0f}};
    }
    const ayt::math::FVector2 visibleHalf = cam.visibleHalfExtents();
    const float c = std::fabs(std::cos(cam.rotationRadians));
    const float s = std::fabs(std::sin(cam.rotationRadians));
    const float halfW = c * visibleHalf.x + s * visibleHalf.y;
    const float halfH = s * visibleHalf.x + c * visibleHalf.y;
    return ayt::math::FRectangle{
        ayt::math::FVector2{cam.positionX - halfW,
                            cam.positionY - halfH},
        ayt::math::FVector2{cam.positionX + halfW,
                            cam.positionY + halfH}};
}

} // namespace ayt::ay2d

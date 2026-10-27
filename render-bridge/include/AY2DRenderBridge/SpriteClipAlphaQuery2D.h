#pragma once

#include <AY2D/SpriteClipResource2D.h>

#include <cstdint>
#include <vector>

namespace ayt::ay2d::renderbridge {

/// World placement of an untrimmed clip canvas around its logical pivot.
/// Rotation is counterclockwise in a Y-up world; scale is world units per
/// source canvas pixel. Mirror reflects around the pivot before rotation.
struct SpriteClipAlphaPlacement2D {
    double anchorX = 0.0;
    double anchorY = 0.0;
    double rotationRadians = 0.0;
    double unitsPerPixel = 1.0;
    bool mirrorX = false;
};

struct SpriteClipAlphaSample2D {
    bool insideFrame = false;
    bool hit = false;
    std::uint8_t alpha = 0;
    /// Original, unmirrored canvas pixel when insideFrame is true.
    std::uint32_t canvasX = 0;
    std::uint32_t canvasY = 0;
};

/// Sample source RGBA8 alpha for an occasional world-space pick. The CPU
/// closure must include the frame's atlas page; this function resolves it by
/// logical path, independent of lease order. Threshold is 1..255. Valid
/// misses clear out; malformed geometry/texture/input leaves out unchanged.
/// This uses exact source texels, not GPU filtering or a physics collider.
[[nodiscard]] bool sampleSpriteClipAlpha2D(
    const SpriteClipSet2D& clips, const SpriteClipFrame2D& frame,
    const std::vector<SpriteClipPageLease2D>& cpuPages,
    const SpriteClipAlphaPlacement2D& placement,
    double worldX, double worldY, std::uint8_t threshold,
    SpriteClipAlphaSample2D& out) noexcept;

} // namespace ayt::ay2d::renderbridge

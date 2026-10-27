#include <AY2DRenderBridge/SpriteClipAlphaQuery2D.h>

#include <AYResource/assetsDefs/ITexture.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ayt::ay2d::renderbridge {

bool sampleSpriteClipAlpha2D(
    const SpriteClipSet2D& clips, const SpriteClipFrame2D& frame,
    const std::vector<SpriteClipPageLease2D>& cpuPages,
    const SpriteClipAlphaPlacement2D& placement,
    double worldX, double worldY, std::uint8_t threshold,
    SpriteClipAlphaSample2D& out) noexcept {
    if (threshold == 0 || frame.page >= clips.pages.size() ||
        !std::isfinite(worldX) || !std::isfinite(worldY) ||
        !std::isfinite(placement.anchorX) ||
        !std::isfinite(placement.anchorY) ||
        !std::isfinite(placement.rotationRadians) ||
        !std::isfinite(placement.unitsPerPixel) ||
        placement.unitsPerPixel <= 0.0)
        return false;
    const auto& page = clips.pages[frame.page];
    if (page.width == 0 || page.height == 0 ||
        frame.width == 0 || frame.height == 0 ||
        frame.x > page.width || frame.y > page.height ||
        frame.width > page.width - frame.x ||
        frame.height > page.height - frame.y ||
        frame.trimX > frame.canvasWidth ||
        frame.trimY > frame.canvasHeight ||
        frame.width > frame.canvasWidth - frame.trimX ||
        frame.height > frame.canvasHeight - frame.trimY)
        return false;
    const auto lease = std::find_if(cpuPages.begin(), cpuPages.end(),
        [&](const SpriteClipPageLease2D& candidate) {
            return candidate.logicalPath == page.texturePath;
        });
    if (lease == cpuPages.end() || !lease->texture ||
        !lease->texture->isLoaded() ||
        lease->texture->getFormat() != resource::TextureFormat::RGBA8 ||
        lease->texture->getWidth() != page.width ||
        lease->texture->getHeight() != page.height ||
        !lease->texture->getMipmapData(0) ||
        lease->texture->getMipmapSize(0) !=
            std::uint64_t(page.width) * page.height * 4u)
        return false;

    const double dx = worldX - placement.anchorX;
    const double dy = worldY - placement.anchorY;
    const double cosine = std::cos(placement.rotationRadians);
    const double sine = std::sin(placement.rotationRadians);
    const double localX = cosine * dx + sine * dy;
    const double localY = -sine * dx + cosine * dy;
    const double canvasX = frame.pivotX +
        (placement.mirrorX ? -localX : localX) / placement.unitsPerPixel;
    const double canvasY = frame.pivotY - localY / placement.unitsPerPixel;
    if (!std::isfinite(canvasX) || !std::isfinite(canvasY)) return false;
    SpriteClipAlphaSample2D candidate;
    if (canvasX < frame.trimX ||
        canvasX >= std::uint64_t(frame.trimX) + frame.width ||
        canvasY < frame.trimY ||
        canvasY >= std::uint64_t(frame.trimY) + frame.height) {
        out = candidate;
        return true;
    }
    const auto sourceX = static_cast<std::uint32_t>(std::floor(canvasX));
    const auto sourceY = static_cast<std::uint32_t>(std::floor(canvasY));
    const auto atlasX = frame.x + sourceX - frame.trimX;
    const auto atlasY = frame.y + sourceY - frame.trimY;
    const auto offset = (std::uint64_t(atlasY) * page.width + atlasX) * 4u + 3u;
    const auto* rgba = lease->texture->getMipmapData(0);
    candidate.insideFrame = true;
    candidate.alpha = rgba[offset];
    candidate.hit = candidate.alpha >= threshold;
    candidate.canvasX = sourceX;
    candidate.canvasY = sourceY;
    out = candidate;
    return true;
}

} // namespace ayt::ay2d::renderbridge

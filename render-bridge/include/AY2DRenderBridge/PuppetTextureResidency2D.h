#pragma once

#include <AY2D/ParametricSpriteResource2D.h>
#include <AYRenderer.h>

#include <string>
#include <string_view>
#include <vector>

namespace ayt::ay2d::renderbridge {

/// One exclusively owned GPU texture from a published puppet document.
struct PuppetGpuTexture2D {
    std::string logicalPath;
    render::TextureHandle handle{};
};

/// Staged texture set. The host owns its lifetime and must release it before
/// Renderer shutdown. Build a new set, swap it with the current one, rebind
/// presentation materials, then release the old set; a failed build leaves
/// the old set untouched. Copy and move are disabled to avoid silently
/// duplicating or discarding live GPU handles.
struct PuppetGpuTextureSet2D {
    PuppetGpuTextureSet2D() = default;
    PuppetGpuTextureSet2D(const PuppetGpuTextureSet2D&) = delete;
    PuppetGpuTextureSet2D& operator=(const PuppetGpuTextureSet2D&) = delete;
    PuppetGpuTextureSet2D(PuppetGpuTextureSet2D&&) = delete;
    PuppetGpuTextureSet2D& operator=(PuppetGpuTextureSet2D&&) = delete;
    void swap(PuppetGpuTextureSet2D& other) noexcept
    { textures.swap(other.textures); }
    std::vector<PuppetGpuTexture2D> textures;
};

/// Upload the complete, sorted CPU lease closure of a loaded .pup document.
/// Only RGBA8 base mip data is accepted; each image is at most 64 MiB and the
/// set at most 256 MiB. `out` must be empty. No cache key is used, so every
/// successful call returns an independent texture set. On failure, `out`
/// remains empty and all partially uploaded handles are destroyed.
[[nodiscard]] bool createPuppetGpuTextureSet2D(
    render::Renderer& renderer, const ParametricSpriteResource2D& document,
    const std::vector<ParametricSpriteTextureLease2D>& cpuTextures,
    PuppetGpuTextureSet2D& out, std::string& error);

/// Find a texture by its project-relative path. The handle borrows set
/// ownership and becomes invalid after releasePuppetGpuTextureSet2D.
[[nodiscard]] render::TextureHandle findPuppetGpuTexture2D(
    const PuppetGpuTextureSet2D& set, std::string_view logicalPath) noexcept;

/// Destroy all textures owned by set and clear it. Repeated release is safe.
void releasePuppetGpuTextureSet2D(render::Renderer& renderer,
                                  PuppetGpuTextureSet2D& set) noexcept;

} // namespace ayt::ay2d::renderbridge

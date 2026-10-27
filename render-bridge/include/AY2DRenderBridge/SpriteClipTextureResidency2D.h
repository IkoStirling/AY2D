#pragma once

#include <AY2D/SpriteClipResource2D.h>
#include <AYRenderer.h>

#include <string>
#include <string_view>
#include <vector>

namespace ayt::ay2d::renderbridge {

struct SpriteClipGpuPage2D {
    std::string logicalPath;
    render::TextureHandle handle{};
};

/// Exclusively owned atlas pages for one published clip document. Stage a
/// replacement, rebind visual Sprites, then retire the old set after earlier
/// render frames finish. The host releases the set before Renderer shutdown.
struct SpriteClipGpuPageSet2D {
    SpriteClipGpuPageSet2D() = default;
    SpriteClipGpuPageSet2D(const SpriteClipGpuPageSet2D&) = delete;
    SpriteClipGpuPageSet2D& operator=(const SpriteClipGpuPageSet2D&) = delete;
    SpriteClipGpuPageSet2D(SpriteClipGpuPageSet2D&&) = delete;
    SpriteClipGpuPageSet2D& operator=(SpriteClipGpuPageSet2D&&) = delete;
    void swap(SpriteClipGpuPageSet2D& other) noexcept
    { pages.swap(other.pages); }
    std::vector<SpriteClipGpuPage2D> pages;
};

/// Upload the complete, sorted CPU page lease closure. The destination must
/// be empty. Paths, dimensions, RGBA8 base mip and a 256 MiB set budget are
/// checked before upload. Failure destroys partial uploads and preserves out.
[[nodiscard]] bool createSpriteClipGpuPageSet2D(
    render::Renderer& renderer, const SpriteClipResource2D& document,
    const std::vector<SpriteClipPageLease2D>& cpuPages,
    SpriteClipGpuPageSet2D& out, std::string& error);

/// Borrow a handle by logical atlas path; it expires when the set is released.
[[nodiscard]] render::TextureHandle findSpriteClipGpuPage2D(
    const SpriteClipGpuPageSet2D& set, std::string_view logicalPath) noexcept;

/// Destroy owned Renderer textures. Repeated release is safe.
void releaseSpriteClipGpuPageSet2D(render::Renderer& renderer,
                                   SpriteClipGpuPageSet2D& set) noexcept;

} // namespace ayt::ay2d::renderbridge

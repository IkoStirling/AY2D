#pragma once

#include <AY2D/SpriteClipResource2D.h>
#include <AYRenderer.h>

#include <string>
#include <string_view>
#include <cstdint>
#include <utility>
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
    { pages.swap(other.pages); std::swap(rgba8Bytes, other.rgba8Bytes); }
    std::vector<SpriteClipGpuPage2D> pages;
    /// Base-level RGBA8 payload owned by this set; excludes driver overhead.
    std::uint64_t rgba8Bytes = 0;
};

/// Validate the complete CPU closure and report exact RGBA8 base-level bytes.
/// Failure preserves outBytes. Does not upload or allocate GPU resources.
[[nodiscard]] bool measureSpriteClipGpuPages2D(
    const SpriteClipResource2D& document,
    const std::vector<SpriteClipPageLease2D>& cpuPages,
    std::uint64_t& outBytes, std::string& error);

/// Upload the complete, sorted CPU page lease closure. The destination must
/// be empty. Paths, dimensions, RGBA8 base mip and a 256 MiB set budget are
/// checked before upload. A caller may choose a lower per-set budget. Failure
/// destroys partial uploads and preserves out.
[[nodiscard]] bool createSpriteClipGpuPageSet2D(
    render::Renderer& renderer, const SpriteClipResource2D& document,
    const std::vector<SpriteClipPageLease2D>& cpuPages,
    SpriteClipGpuPageSet2D& out, std::string& error,
    std::uint64_t maxRgba8Bytes = 256ull * 1024 * 1024);

/// Borrow a handle by logical atlas path; it expires when the set is released.
[[nodiscard]] render::TextureHandle findSpriteClipGpuPage2D(
    const SpriteClipGpuPageSet2D& set, std::string_view logicalPath) noexcept;

/// Destroy owned Renderer textures. Repeated release is safe.
void releaseSpriteClipGpuPageSet2D(render::Renderer& renderer,
                                   SpriteClipGpuPageSet2D& set) noexcept;

} // namespace ayt::ay2d::renderbridge

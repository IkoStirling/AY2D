#include <AY2DRenderBridge/SpriteClipTextureResidency2D.h>

#include <AYResource/assetsDefs/ITexture.h>

#include <algorithm>
#include <cstdint>
#include <new>
#include <utility>

namespace ayt::ay2d::renderbridge {
namespace {
constexpr std::uint64_t kMaxImageBytes = 64ull * 1024 * 1024;
constexpr std::uint64_t kMaxSetBytes = 256ull * 1024 * 1024;
}

bool measureSpriteClipGpuPages2D(
    const SpriteClipResource2D& document,
    const std::vector<SpriteClipPageLease2D>& cpuPages,
    std::uint64_t& outBytes, std::string& error) {
    const auto& expected = document.pagePaths();
    if (!document.isLoaded() || expected.empty() ||
        cpuPages.size() != expected.size()) {
        error = "Complete loaded sprite clip page closure required";
        return false;
    }
    std::uint64_t total = 0;
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const auto& lease = cpuPages[i];
        const auto& image = lease.texture;
        if (lease.logicalPath != expected[i] || !image ||
            !image->isLoaded() ||
            image->getFormat() != resource::TextureFormat::RGBA8) {
            error = "Sprite clip page path or RGBA8 resource invalid: " + expected[i];
            return false;
        }
        const auto page = std::find_if(document.clips().pages.begin(),
            document.clips().pages.end(), [&](const SpriteClipPage2D& candidate) {
                return candidate.texturePath == expected[i];
            });
        const auto width = image->getWidth(), height = image->getHeight();
        const std::uint64_t bytes = std::uint64_t(width) * height * 4u;
        if (page == document.clips().pages.end() ||
            width != page->width || height != page->height ||
            bytes > kMaxImageBytes || total > kMaxSetBytes - bytes ||
            !image->getMipmapData(0) || image->getMipmapSize(0) != bytes) {
            error = "Sprite clip page dimensions or base mip invalid: " + expected[i];
            return false;
        }
        total += bytes;
    }
    outBytes = total;
    error.clear();
    return true;
}

bool createSpriteClipGpuPageSet2D(
    render::Renderer& renderer, const SpriteClipResource2D& document,
    const std::vector<SpriteClipPageLease2D>& cpuPages,
    SpriteClipGpuPageSet2D& out, std::string& error,
    std::uint64_t maxRgba8Bytes) {
    if (!out.pages.empty() || out.rgba8Bytes != 0) {
        error = "GPU page destination must be empty";
        return false;
    }
    std::uint64_t total = 0;
    if (!measureSpriteClipGpuPages2D(document, cpuPages, total, error))
        return false;
    if (total > maxRgba8Bytes) {
        error = "Sprite clip GPU page set exceeds caller budget";
        return false;
    }
    SpriteClipGpuPageSet2D candidate;
    try {
        candidate.pages.reserve(cpuPages.size());
        for (const auto& lease : cpuPages) {
            std::string path = lease.logicalPath;
            const auto& image = *lease.texture;
            auto handle = renderer.createTextureFromRgba8(
                image.getWidth(), image.getHeight(), image.getMipmapData(0));
            if (!handle.isValid()) {
                releaseSpriteClipGpuPageSet2D(renderer, candidate);
                error = "GPU upload failed for sprite clip page: " + path;
                return false;
            }
            candidate.pages.push_back({std::move(path), handle});
        }
    } catch (const std::bad_alloc&) {
        releaseSpriteClipGpuPageSet2D(renderer, candidate);
        error = "GPU page set allocation failed";
        return false;
    }
    candidate.rgba8Bytes = total;
    out.swap(candidate);
    error.clear();
    return true;
}

render::TextureHandle findSpriteClipGpuPage2D(
    const SpriteClipGpuPageSet2D& set, std::string_view logicalPath) noexcept {
    const auto found = std::lower_bound(set.pages.begin(), set.pages.end(),
        logicalPath, [](const SpriteClipGpuPage2D& entry, std::string_view path) {
            return entry.logicalPath < path;
        });
    return found != set.pages.end() && found->logicalPath == logicalPath
        ? found->handle : render::TextureHandle{};
}

void releaseSpriteClipGpuPageSet2D(render::Renderer& renderer,
                                   SpriteClipGpuPageSet2D& set) noexcept {
    for (auto& page : set.pages) renderer.destroyTexture(page.handle);
    set.pages.clear();
    set.rgba8Bytes = 0;
}

} // namespace ayt::ay2d::renderbridge

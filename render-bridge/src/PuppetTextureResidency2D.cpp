#include <AY2DRenderBridge/PuppetTextureResidency2D.h>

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

bool createPuppetGpuTextureSet2D(
    render::Renderer& renderer, const ParametricSpriteResource2D& document,
    const std::vector<ParametricSpriteTextureLease2D>& cpuTextures,
    PuppetGpuTextureSet2D& out, std::string& error) {
    if (!out.textures.empty()) {
        error = "GPU texture destination must be empty";
        return false;
    }
    const auto& expected = document.texturePaths();
    if (!document.isLoaded() || expected.empty() ||
        cpuTextures.size() != expected.size()) {
        error = "Complete loaded puppet texture closure required";
        return false;
    }
    std::uint64_t total = 0;
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const auto& lease = cpuTextures[i];
        const auto& image = lease.texture;
        if (lease.logicalPath != expected[i] || !image ||
            !image->isLoaded() ||
            image->getFormat() != resource::TextureFormat::RGBA8) {
            error = "Puppet texture path or RGBA8 resource invalid: " + expected[i];
            return false;
        }
        const auto width = image->getWidth(), height = image->getHeight();
        const std::uint64_t bytes = std::uint64_t(width) * height * 4u;
        if (!width || !height || width > 8192 || height > 8192 ||
            bytes > kMaxImageBytes || total > kMaxSetBytes - bytes ||
            !image->getMipmapData(0) || image->getMipmapSize(0) != bytes) {
            error = "Puppet texture base mip exceeds RGBA8 budget: " + expected[i];
            return false;
        }
        total += bytes;
    }
    PuppetGpuTextureSet2D candidate;
    try {
        candidate.textures.reserve(expected.size());
        for (const auto& lease : cpuTextures) {
            // Allocate the path before the GPU handle. With reserved capacity,
            // moving it into the vector cannot fail after texture creation.
            std::string path = lease.logicalPath;
            const auto& image = *lease.texture;
            auto handle = renderer.createTextureFromRgba8(
                image.getWidth(), image.getHeight(), image.getMipmapData(0));
            if (!handle.isValid()) {
                releasePuppetGpuTextureSet2D(renderer, candidate);
                error = "GPU upload failed for puppet texture: " + path;
                return false;
            }
            candidate.textures.push_back({std::move(path), handle});
        }
    } catch (const std::bad_alloc&) {
        releasePuppetGpuTextureSet2D(renderer, candidate);
        error = "GPU texture set allocation failed";
        return false;
    }
    out.textures.swap(candidate.textures);
    error.clear();
    return true;
}

render::TextureHandle findPuppetGpuTexture2D(
    const PuppetGpuTextureSet2D& set, std::string_view logicalPath) noexcept {
    const auto found = std::lower_bound(set.textures.begin(), set.textures.end(),
        logicalPath, [](const PuppetGpuTexture2D& entry, std::string_view path) {
            return entry.logicalPath < path;
        });
    return found != set.textures.end() && found->logicalPath == logicalPath
        ? found->handle : render::TextureHandle{};
}

void releasePuppetGpuTextureSet2D(render::Renderer& renderer,
                                  PuppetGpuTextureSet2D& set) noexcept {
    for (auto& entry : set.textures)
        renderer.destroyTexture(entry.handle);
    set.textures.clear();
}

} // namespace ayt::ay2d::renderbridge

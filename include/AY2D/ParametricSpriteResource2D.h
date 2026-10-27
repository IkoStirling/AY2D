#pragma once

#include <AY2D/ParametricSpriteRig2D.h>
#include <AYResource/IResource.h>
#include <AYResource/IResourceLoader.h>
#include <AYResource/assetsDefs/ITexture.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ayt::resource { class ResourceManager; }

namespace ayt::ay2d {

/// Optional CPU resource for a published .pup document. The parsed rig and
/// sorted project-relative texture paths are immutable until unload; gameplay
/// copies the rig for live parameter writes and acquires textures separately.
class ParametricSpriteResource2D final : public resource::IResource {
public:
    [[nodiscard]] bool load(const std::string& path) override;
    [[nodiscard]] bool loadFromBytes(std::string_view bytes,
                                     std::string path = {});
    [[nodiscard]] bool unload() override;
    [[nodiscard]] std::size_t sizeInBytes() const override;
    [[nodiscard]] const ParametricSpriteRig2D& rig() const noexcept
    { return rig_; }
    [[nodiscard]] const std::vector<std::string>& texturePaths() const noexcept
    { return texturePaths_; }

private:
    ParametricSpriteRig2D rig_;
    std::vector<std::string> texturePaths_;
    std::size_t sourceBytes_ = 0;
};

class ParametricSpriteResourceLoader2D final : public resource::IResourceLoader {
public:
    [[nodiscard]] bool canLoad(const std::string& path) const override;
    [[nodiscard]] const char* getResourceType() const override;
    [[nodiscard]] std::shared_ptr<resource::IResource> load(
        const std::string& path) override;
    [[nodiscard]] std::shared_ptr<resource::IResource> loadFromBinary(
        const void* data, std::size_t size) override;
    [[nodiscard]] std::shared_ptr<resource::IResource> loadAsync(
        const std::string& path,
        std::function<void(std::shared_ptr<resource::IResource>)> callback = {}) override;
};

/// Register on the owning Host thread after ResourceRegistry bootstrap and
/// before concurrent loads. Link AY2DPuppetResources explicitly.
[[nodiscard]] bool registerParametricSpriteResource2D();

struct ParametricSpriteTextureLease2D {
    std::string logicalPath;
    std::shared_ptr<resource::ITexture> texture;
};

/// Acquire the complete published texture set before replacing out. The
/// manager may cache a prefix during failure, but out keeps its prior leases.
/// A mounted database uses logical package keys; otherwise assetRoot resolves
/// loose files (relative or absolute). It may be empty for Pak-only content.
/// Call on the manager's owner thread.
[[nodiscard]] bool acquireParametricSpriteTextures2D(
    resource::ResourceManager& manager,
    const ParametricSpriteResource2D& document,
    const std::string& assetRoot,
    std::vector<ParametricSpriteTextureLease2D>& out,
    std::string& error);

} // namespace ayt::ay2d

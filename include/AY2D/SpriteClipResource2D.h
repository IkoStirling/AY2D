#pragma once

#include <AY2D/SpriteClip2D.h>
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

/// Optional ResourceManager adapter for a published .spc document. The set
/// and sorted atlas paths remain immutable until unload. Atlas image ownership
/// and GPU residency are separate; keep this resource alive while a player
/// borrows its set. Link AY2DSpriteClipResources explicitly.
class SpriteClipResource2D final : public resource::IResource {
public:
    [[nodiscard]] bool load(const std::string& path) override;
    [[nodiscard]] bool loadFromBytes(std::string_view bytes,
                                     std::string path = {});
    [[nodiscard]] bool unload() override;
    [[nodiscard]] std::size_t sizeInBytes() const override;
    [[nodiscard]] const SpriteClipSet2D& clips() const noexcept { return clips_; }
    [[nodiscard]] const std::vector<std::string>& pagePaths() const noexcept
    { return pagePaths_; }

private:
    SpriteClipSet2D clips_;
    std::vector<std::string> pagePaths_;
    std::size_t sourceBytes_ = 0;
};

class SpriteClipResourceLoader2D final : public resource::IResourceLoader {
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
/// before concurrent loads. Registration does not acquire atlas images.
[[nodiscard]] bool registerSpriteClipResource2D();

struct SpriteClipPageLease2D {
    std::string logicalPath;
    std::shared_ptr<resource::ITexture> texture;
};

/// Acquire and validate every atlas page before replacing out. A mounted
/// package uses logical keys; loose assets resolve beneath assetRoot. Failure
/// leaves existing leases untouched, although ResourceManager may cache a
/// successfully loaded prefix. Call on the ResourceManager owner thread.
[[nodiscard]] bool acquireSpriteClipPages2D(
    resource::ResourceManager& manager,
    const SpriteClipResource2D& document,
    const std::string& assetRoot,
    std::vector<SpriteClipPageLease2D>& out,
    std::string& error);

/// Read a loose .spc and all PNG pages directly from disk for authoring
/// refresh. This bypasses ResourceManager's immutable L2 cache, rejects linked
/// paths and partial/oversized images, and replaces outputs only after the
/// complete bundle decodes. PNG suffixes are case insensitive. The decoded
/// RGBA8 budget is 128 MiB per page and 256 MiB for the complete bundle.
/// The host stages GPU handles before swapping live
/// presentation state. Do not use this for Pak/virtual resource keys.
[[nodiscard]] bool stageLooseSpriteClipBundle2D(
    const std::string& assetRoot, const std::string& documentRelative,
    std::shared_ptr<SpriteClipResource2D>& outDocument,
    std::vector<SpriteClipPageLease2D>& outPages,
    std::string& error);

} // namespace ayt::ay2d

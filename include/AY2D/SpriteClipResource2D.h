#pragma once

#include <AY2D/SpriteClip2D.h>
#include <AYResource/IResource.h>
#include <AYResource/IResourceLoader.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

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

} // namespace ayt::ay2d

#pragma once

#include <AY2DEditor/SpriteClipRouteDocument2D.h>
#include <AYResource/IResource.h>
#include <AYResource/IResourceLoader.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace ayt::ay2d {

/// Bounded, schema-validated route document resource for loose or Pak bytes.
/// Version 2 binds a canonical .spc logical path; configureMap checks all
/// names against the loaded immutable clip set and preserves out on failure.
class SpriteClipRouteResource2D final : public resource::IResource {
public:
    [[nodiscard]] bool load(const std::string& path) override;
    [[nodiscard]] bool loadFromBytes(std::string_view bytes,
                                     std::string path = {});
    [[nodiscard]] bool unload() override;
    [[nodiscard]] std::size_t sizeInBytes() const override;
    [[nodiscard]] std::string_view clipDocument() const noexcept
    { return data_.clipDocument; }
    [[nodiscard]] bool configureMap(const SpriteClipSet2D& clips,
                                    std::string_view expectedClipDocument,
                                    SpriteClipMap2D& out,
                                    std::string* error = nullptr) const;
private:
    editor::SpriteClipRouteDocumentData2D data_;
    std::size_t sourceBytes_ = 0;
};

class SpriteClipRouteResourceLoader2D final : public resource::IResourceLoader {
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

/// Register after ResourceRegistry bootstrap, before concurrent loads.
[[nodiscard]] bool registerSpriteClipRouteResource2D();

} // namespace ayt::ay2d

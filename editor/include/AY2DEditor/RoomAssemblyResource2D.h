#pragma once

#include <AY2D/RoomAssembly2D.h>
#include <AYResource/IResource.h>
#include <AYResource/IResourceLoader.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace ayt::ay2d::editor {

/// CPU-only authored or cooked room recipe. Its config is read-only after
/// successful loading; the game still audits seeds and publishes rooms at a
/// quiet phase.
class RoomAssemblyResource2D final : public resource::IResource {
public:
    [[nodiscard]] bool load(const std::string& path) override;
    [[nodiscard]] bool loadFromBytes(std::string_view bytes,
                                     std::string path = {});
    [[nodiscard]] bool unload() override;
    [[nodiscard]] std::size_t sizeInBytes() const override;
    [[nodiscard]] const RoomAssemblyConfig2D& config() const noexcept
    { return config_; }

private:
    RoomAssemblyConfig2D config_;
    std::size_t sourceBytes_ = 0;
};

class RoomAssemblyResourceLoader2D final : public resource::IResourceLoader {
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

/// Register on the owning Host thread before concurrent loads. The caller
/// links AY2DRoomResources explicitly; no global engine bootstrap is changed.
[[nodiscard]] bool registerRoomAssemblyResource2D();

} // namespace ayt::ay2d::editor

#include <AY2DEditor/RoomAssemblyResource2D.h>
#include <AY2DEditor/RoomAssemblyDocument2D.h>
#include <AY2DEditor/RoomAssemblyCook2D.h>

#include <AYAssetFormat/AssetFormat.h>
#include <AYResource/ResourceRegistry.h>

#include <fstream>
#include <utility>

namespace ayt::ay2d::editor {
namespace {

constexpr std::size_t kMaxDocumentBytes = 4 * 1024 * 1024;
constexpr const char* kResourceType = "RoomAssembly2D";

std::unique_ptr<resource::IResourceLoader> makeLoader() {
    return std::make_unique<RoomAssemblyResourceLoader2D>();
}

} // namespace

bool RoomAssemblyResource2D::load(const std::string& path) {
    if (!asset_format::matchesPath(path, asset_format::Id::RoomAssembly2D)
        && !asset_format::matchesPath(path,
                                      asset_format::Id::RoomAssemblyCooked2D))
        return false;
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) return false;
    const std::streamoff length = input.tellg();
    if (length < 0 || static_cast<std::uint64_t>(length)
            > kRoomAssemblyCooked2DMaxBytes)
        return false;
    input.seekg(0);
    std::string bytes(static_cast<std::size_t>(length), '\0');
    if (!input.read(bytes.data(), length)) return false;
    if (input.peek() != std::char_traits<char>::eof() || input.bad())
        return false;
    return loadFromBytes(bytes, path);
}

bool RoomAssemblyResource2D::loadFromBytes(std::string_view bytes,
                                           std::string path) {
    const bool cooked = path.empty()
        ? bytes.starts_with("AYRM")
        : asset_format::matchesPath(path,
                                    asset_format::Id::RoomAssemblyCooked2D);
    if (bytes.size() > (cooked ? kRoomAssemblyCooked2DMaxBytes
                               : kMaxDocumentBytes)) return false;
    RoomAssemblyConfig2D parsed;
    std::string error;
    if (cooked) {
        const auto payload = std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size());
        if (!decodeRoomAssemblyCooked2D(payload, parsed, error)) return false;
    } else if (!loadRoomAssemblyDocument2D(std::string(bytes), parsed, error)) {
        return false;
    }
    config_ = std::move(parsed);
    sourceBytes_ = bytes.size();
    _path = std::move(path);
    _type = kResourceType;
    setLoaded(true);
    return true;
}

bool RoomAssemblyResource2D::unload() {
    config_ = {};
    sourceBytes_ = 0;
    _path.clear();
    setLoaded(false);
    return true;
}

std::size_t RoomAssemblyResource2D::sizeInBytes() const {
    // Source size is a stable lower-bound proxy, not an exact heap report.
    return sourceBytes_;
}

bool RoomAssemblyResourceLoader2D::canLoad(const std::string& path) const {
    return asset_format::matchesPath(path, asset_format::Id::RoomAssembly2D)
        || asset_format::matchesPath(path,
                                     asset_format::Id::RoomAssemblyCooked2D);
}

const char* RoomAssemblyResourceLoader2D::getResourceType() const {
    return kResourceType;
}

std::shared_ptr<resource::IResource> RoomAssemblyResourceLoader2D::load(
    const std::string& path) {
    auto asset = std::make_shared<RoomAssemblyResource2D>();
    return asset->load(path) ? asset : nullptr;
}

std::shared_ptr<resource::IResource> RoomAssemblyResourceLoader2D::loadFromBinary(
    const void* data, std::size_t size) {
    if ((!data && size) || size > kRoomAssemblyCooked2DMaxBytes) return nullptr;
    auto asset = std::make_shared<RoomAssemblyResource2D>();
    const auto bytes = std::string_view(
        data ? static_cast<const char*>(data) : "", size);
    return asset->loadFromBytes(bytes) ? asset : nullptr;
}

std::shared_ptr<resource::IResource> RoomAssemblyResourceLoader2D::loadAsync(
    const std::string& path,
    std::function<void(std::shared_ptr<resource::IResource>)> callback) {
    auto asset = load(path);
    if (callback) callback(asset);
    return asset;
}

bool registerRoomAssemblyResource2D() {
    return resource::ResourceRegistry::registerExtension(
        std::string(asset_format::suffix(asset_format::Id::RoomAssembly2D)),
        kResourceType)
        && resource::ResourceRegistry::registerExtension(
            std::string(asset_format::suffix(
                asset_format::Id::RoomAssemblyCooked2D)), kResourceType)
        && resource::ResourceRegistry::registerLoader(
            kResourceType, &makeLoader);
}

} // namespace ayt::ay2d::editor

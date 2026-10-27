#include <AY2D/ParametricSpriteResource2D.h>
#include <AY2D/ParametricSpriteCodec2D.h>

#include <AYAssetFormat/AssetFormat.h>
#include <AYResource/ResourceRegistry.h>
#include <AYResource/ResourceManager.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <utility>

namespace ayt::ay2d {
namespace {

constexpr std::size_t kMaxDocumentBytes = 4u * 1024u * 1024u;
constexpr const char* kResourceType = "ParametricSpriteDocument2D";

std::unique_ptr<resource::IResourceLoader> makeLoader() {
    return std::make_unique<ParametricSpriteResourceLoader2D>();
}

} // namespace

bool ParametricSpriteResource2D::load(const std::string& path) {
    if (!asset_format::matchesPath(path,
            asset_format::Id::ParametricSpriteDocument2D)) return false;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(
            std::filesystem::symlink_status(path, ec)) || ec) return false;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > kMaxDocumentBytes) return false;
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::string bytes(static_cast<std::size_t>(size), '\0');
    if (!input.read(bytes.data(), static_cast<std::streamsize>(size)) ||
        input.peek() != std::char_traits<char>::eof() || input.bad()) return false;
    return loadFromBytes(bytes, path);
}

bool ParametricSpriteResource2D::loadFromBytes(std::string_view bytes,
                                               std::string path) {
    if (bytes.size() > kMaxDocumentBytes ||
        (!path.empty() && !asset_format::matchesPath(path,
            asset_format::Id::ParametricSpriteDocument2D))) return false;
    ParametricSpriteRig2D candidate;
    std::string error;
    if (!decodeParametricSpriteDocument2D(bytes, candidate, error))
        return false;
    std::vector<std::string> paths;
    for (std::size_t i = 0; i < candidate.layerCount(); ++i) {
        const auto& layer = candidate.layer(i);
        paths.push_back(layer.texturePath);
        if (!layer.maskTexturePath.empty())
            paths.push_back(layer.maskTexturePath);
        for (const auto& variant : layer.variants)
            paths.push_back(variant.texturePath);
    }
    std::sort(paths.begin(), paths.end());
    paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
    rig_ = std::move(candidate);
    texturePaths_ = std::move(paths);
    sourceBytes_ = bytes.size();
    _path = std::move(path);
    _type = kResourceType;
    setLoaded(true);
    return true;
}

bool ParametricSpriteResource2D::unload() {
    rig_ = {};
    texturePaths_.clear();
    sourceBytes_ = 0;
    _path.clear();
    setLoaded(false);
    return true;
}

std::size_t ParametricSpriteResource2D::sizeInBytes() const {
    // Source bytes are a lower-bound proxy, not a full decoded heap report.
    return sourceBytes_;
}

bool ParametricSpriteResourceLoader2D::canLoad(
    const std::string& path) const {
    return asset_format::matchesPath(path,
        asset_format::Id::ParametricSpriteDocument2D);
}

const char* ParametricSpriteResourceLoader2D::getResourceType() const {
    return kResourceType;
}

std::shared_ptr<resource::IResource> ParametricSpriteResourceLoader2D::load(
    const std::string& path) {
    auto value = std::make_shared<ParametricSpriteResource2D>();
    return value->load(path) ? value : nullptr;
}

std::shared_ptr<resource::IResource>
ParametricSpriteResourceLoader2D::loadFromBinary(
    const void* data, std::size_t size) {
    if ((!data && size) || size > kMaxDocumentBytes) return nullptr;
    auto value = std::make_shared<ParametricSpriteResource2D>();
    const auto bytes = std::string_view(
        data ? static_cast<const char*>(data) : "", size);
    return value->loadFromBytes(bytes) ? value : nullptr;
}

std::shared_ptr<resource::IResource>
ParametricSpriteResourceLoader2D::loadAsync(
    const std::string& path,
    std::function<void(std::shared_ptr<resource::IResource>)> callback) {
    auto value = load(path);
    if (callback) callback(value);
    return value;
}

bool registerParametricSpriteResource2D() {
    return resource::ResourceRegistry::registerExtension(
        std::string(asset_format::suffix(
            asset_format::Id::ParametricSpriteDocument2D)),
        kResourceType) && resource::ResourceRegistry::registerLoader(
            kResourceType, &makeLoader);
}

bool acquireParametricSpriteTextures2D(
    resource::ResourceManager& manager,
    const ParametricSpriteResource2D& document,
    const std::string& assetRoot,
    std::vector<ParametricSpriteTextureLease2D>& out,
    std::string& error) {
    namespace fs = std::filesystem;
    const fs::path root(assetRoot);
    if (!document.isLoaded() || document.texturePaths().empty()) {
        error = "Loaded puppet document required";
        return false;
    }
    std::vector<ParametricSpriteTextureLease2D> candidate;
    candidate.reserve(document.texturePaths().size());
    for (const auto& logical : document.texturePaths()) {
        const auto packaged = manager.hasDatabaseResource(logical);
        if (!packaged && root.empty()) {
            error = "Puppet texture has no mounted package or asset root: "
                + logical;
            return false;
        }
        const auto key = packaged ? logical :
            (root / fs::path(logical)).string();
        auto texture = manager.load<resource::ITexture>(key);
        if (!texture || !texture->isLoaded() ||
            !texture->getWidth() || !texture->getHeight()) {
            error = "Puppet texture unavailable or invalid: " + logical;
            return false;
        }
        candidate.push_back({logical, std::move(texture)});
    }
    out.swap(candidate);
    error.clear();
    return true;
}

} // namespace ayt::ay2d

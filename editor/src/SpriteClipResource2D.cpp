#include <AY2D/SpriteClipResource2D.h>
#include <AY2DEditor/SpriteClipDocument2D.h>

#include <AYAssetFormat/AssetFormat.h>
#include <AYResource/ResourceRegistry.h>
#include <AYResource/ResourceManager.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace ayt::ay2d {
namespace {
constexpr std::size_t kMaxDocumentBytes = 8u * 1024u * 1024u;
constexpr const char* kResourceType = "SpriteClipDocument2D";

std::unique_ptr<resource::IResourceLoader> makeLoader() {
    return std::make_unique<SpriteClipResourceLoader2D>();
}
} // namespace

bool SpriteClipResource2D::load(const std::string& path) {
    if (!asset_format::matchesPath(path,
            asset_format::Id::SpriteClipDocument2D)) return false;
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

bool SpriteClipResource2D::loadFromBytes(std::string_view bytes,
                                         std::string path) {
    if (bytes.size() > kMaxDocumentBytes ||
        (!path.empty() && !asset_format::matchesPath(path,
            asset_format::Id::SpriteClipDocument2D))) return false;
    SpriteClipSet2D candidate;
    if (!editor::decodeSpriteClipDocument2D(bytes, candidate)) return false;
    std::vector<std::string> pages;
    pages.reserve(candidate.pages.size());
    for (const auto& page : candidate.pages) pages.push_back(page.texturePath);
    std::sort(pages.begin(), pages.end());
    pages.erase(std::unique(pages.begin(), pages.end()), pages.end());
    clips_ = std::move(candidate);
    pagePaths_ = std::move(pages);
    sourceBytes_ = bytes.size();
    _path = std::move(path);
    _type = kResourceType;
    setLoaded(true);
    return true;
}

bool SpriteClipResource2D::unload() {
    clips_ = {};
    pagePaths_.clear();
    sourceBytes_ = 0;
    _path.clear();
    setLoaded(false);
    return true;
}

std::size_t SpriteClipResource2D::sizeInBytes() const {
    return sourceBytes_;
}

bool SpriteClipResourceLoader2D::canLoad(const std::string& path) const {
    return asset_format::matchesPath(path,
        asset_format::Id::SpriteClipDocument2D);
}

const char* SpriteClipResourceLoader2D::getResourceType() const {
    return kResourceType;
}

std::shared_ptr<resource::IResource> SpriteClipResourceLoader2D::load(
    const std::string& path) {
    auto value = std::make_shared<SpriteClipResource2D>();
    return value->load(path) ? value : nullptr;
}

std::shared_ptr<resource::IResource>
SpriteClipResourceLoader2D::loadFromBinary(const void* data, std::size_t size) {
    if ((!data && size) || size > kMaxDocumentBytes) return nullptr;
    auto value = std::make_shared<SpriteClipResource2D>();
    const auto bytes = std::string_view(
        data ? static_cast<const char*>(data) : "", size);
    return value->loadFromBytes(bytes) ? value : nullptr;
}

std::shared_ptr<resource::IResource> SpriteClipResourceLoader2D::loadAsync(
    const std::string& path,
    std::function<void(std::shared_ptr<resource::IResource>)> callback) {
    auto value = load(path);
    if (callback) callback(value);
    return value;
}

bool registerSpriteClipResource2D() {
    return resource::ResourceRegistry::registerExtension(
        std::string(asset_format::suffix(
            asset_format::Id::SpriteClipDocument2D)),
        kResourceType) && resource::ResourceRegistry::registerLoader(
            kResourceType, &makeLoader);
}

bool acquireSpriteClipPages2D(
    resource::ResourceManager& manager,
    const SpriteClipResource2D& document,
    const std::string& assetRoot,
    std::vector<SpriteClipPageLease2D>& out,
    std::string& error) {
    namespace fs = std::filesystem;
    if (!document.isLoaded() || document.pagePaths().empty()) {
        error = "Loaded sprite clip document required";
        return false;
    }
    std::vector<SpriteClipPageLease2D> candidate;
    candidate.reserve(document.pagePaths().size());
    for (const auto& logical : document.pagePaths()) {
        const bool packaged = manager.hasDatabaseResource(logical);
        if (!packaged && assetRoot.empty()) {
            error = "Sprite clip page has no package or asset root: " + logical;
            return false;
        }
        const auto key = packaged ? logical :
            (fs::path(assetRoot) / fs::path(logical)).string();
        auto texture = manager.load<resource::ITexture>(key);
        const auto page = std::find_if(document.clips().pages.begin(),
            document.clips().pages.end(), [&](const SpriteClipPage2D& value) {
                return value.texturePath == logical;
            });
        if (page == document.clips().pages.end() ||
            !texture || !texture->isLoaded() ||
            texture->getWidth() != page->width ||
            texture->getHeight() != page->height) {
            error = "Sprite clip page unavailable or wrong size: " + logical;
            return false;
        }
        candidate.push_back({logical, std::move(texture)});
    }
    out.swap(candidate);
    error.clear();
    return true;
}

} // namespace ayt::ay2d

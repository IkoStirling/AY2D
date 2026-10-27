#include <AY2D/SpriteClipResource2D.h>
#include <AY2DEditor/SpriteClipRouteResource2D.h>
#include <AY2DEditor/SpriteClipDocument2D.h>

#include <AYAssetFormat/AssetFormat.h>
#include <AYResource/ResourceRegistry.h>
#include <AYResource/ResourceManager.h>
#include <AYResource/Loader/TextureLoader.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace ayt::ay2d {
namespace {
constexpr std::size_t kMaxDocumentBytes = 8u * 1024u * 1024u;
constexpr std::size_t kMaxPageBytes = 16u * 1024u * 1024u;
constexpr std::size_t kMaxPageTotalBytes = 64u * 1024u * 1024u;
constexpr std::uint64_t kMaxDecodedPageBytes = 64ull * 1024 * 1024;
constexpr std::uint64_t kMaxDecodedTotalBytes = 256ull * 1024 * 1024;
constexpr const char* kResourceType = "SpriteClipDocument2D";
constexpr const char* kRouteResourceType = "SpriteClipRoutes2D";
constexpr std::size_t kMaxRouteBytes = 256u * 1024u;

bool ordinaryFileBelow(const std::filesystem::path& root,
                       const std::filesystem::path& relative,
                       std::filesystem::path& found) {
    namespace fs = std::filesystem;
    if (relative.empty() || relative.is_absolute() ||
        relative.has_root_name() || relative.has_root_directory()) return false;
    fs::path current = root;
    std::error_code ec;
    for (const auto& part : relative) {
        if (part.empty() || part == "." || part == "..") return false;
        current /= part;
        const auto status = fs::symlink_status(current, ec);
        if (ec || fs::is_symlink(status)) return false;
    }
    if (!fs::is_regular_file(fs::symlink_status(current, ec)) || ec)
        return false;
    found = std::move(current);
    return true;
}

bool readBounded(const std::filesystem::path& path, std::size_t maximum,
                 std::vector<unsigned char>& bytes) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > maximum) return false;
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::vector<unsigned char> candidate(static_cast<std::size_t>(size));
    if (!input.read(reinterpret_cast<char*>(candidate.data()),
                    static_cast<std::streamsize>(size)) ||
        input.peek() != std::char_traits<char>::eof() || input.bad()) return false;
    bytes.swap(candidate);
    return true;
}

std::unique_ptr<resource::IResourceLoader> makeLoader() {
    return std::make_unique<SpriteClipResourceLoader2D>();
}
std::unique_ptr<resource::IResourceLoader> makeRouteLoader() {
    return std::make_unique<SpriteClipRouteResourceLoader2D>();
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

bool SpriteClipRouteResource2D::load(const std::string& path) {
    if (!asset_format::matchesPath(path,
            asset_format::Id::SpriteClipRoutes2D)) return false;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(
            std::filesystem::symlink_status(path, ec)) || ec) return false;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > kMaxRouteBytes) return false;
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::string bytes(static_cast<std::size_t>(size), '\0');
    if (!input.read(bytes.data(), static_cast<std::streamsize>(size)) ||
        input.peek() != std::char_traits<char>::eof() || input.bad()) return false;
    return loadFromBytes(bytes, path);
}

bool SpriteClipRouteResource2D::loadFromBytes(
    std::string_view bytes, std::string path) {
    if (bytes.empty() || bytes.size() > kMaxRouteBytes ||
        (!path.empty() && !asset_format::matchesPath(path,
            asset_format::Id::SpriteClipRoutes2D))) return false;
    editor::SpriteClipRouteDocumentData2D candidate;
    if (!editor::parseSpriteClipRouteDocument2D(bytes, candidate) ||
        candidate.clipDocument.empty()) return false;
    data_ = std::move(candidate);
    sourceBytes_ = bytes.size();
    _path = std::move(path);
    _type = kRouteResourceType;
    setLoaded(true);
    return true;
}

bool SpriteClipRouteResource2D::unload() {
    data_ = {};
    sourceBytes_ = 0;
    _path.clear();
    setLoaded(false);
    return true;
}

std::size_t SpriteClipRouteResource2D::sizeInBytes() const {
    return sourceBytes_;
}

bool SpriteClipRouteResource2D::configureMap(
    const SpriteClipSet2D& clips, std::string_view expectedClipDocument,
    SpriteClipMap2D& out, std::string* error) const {
    if (!isLoaded() || data_.clipDocument != expectedClipDocument) {
        if (error) *error = "route document references another clip set";
        return false;
    }
    return out.configure(clips, data_.routes, error);
}

bool SpriteClipRouteResourceLoader2D::canLoad(const std::string& path) const {
    return asset_format::matchesPath(path,
        asset_format::Id::SpriteClipRoutes2D);
}

const char* SpriteClipRouteResourceLoader2D::getResourceType() const {
    return kRouteResourceType;
}

std::shared_ptr<resource::IResource> SpriteClipRouteResourceLoader2D::load(
    const std::string& path) {
    auto value = std::make_shared<SpriteClipRouteResource2D>();
    return value->load(path) ? value : nullptr;
}

std::shared_ptr<resource::IResource>
SpriteClipRouteResourceLoader2D::loadFromBinary(
    const void* data, std::size_t size) {
    if ((!data && size) || size > kMaxRouteBytes) return nullptr;
    auto value = std::make_shared<SpriteClipRouteResource2D>();
    const auto bytes = std::string_view(
        data ? static_cast<const char*>(data) : "", size);
    return value->loadFromBytes(bytes) ? value : nullptr;
}

std::shared_ptr<resource::IResource> SpriteClipRouteResourceLoader2D::loadAsync(
    const std::string& path,
    std::function<void(std::shared_ptr<resource::IResource>)> callback) {
    auto value = load(path);
    if (callback) callback(value);
    return value;
}

bool registerSpriteClipRouteResource2D() {
    return resource::ResourceRegistry::registerExtension(
        std::string(asset_format::suffix(asset_format::Id::SpriteClipRoutes2D)),
        kRouteResourceType) && resource::ResourceRegistry::registerLoader(
            kRouteResourceType, &makeRouteLoader);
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

bool stageLooseSpriteClipBundle2D(
    const std::string& assetRoot, const std::string& documentRelative,
    std::shared_ptr<SpriteClipResource2D>& outDocument,
    std::vector<SpriteClipPageLease2D>& outPages,
    std::string& error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root(assetRoot);
    const auto rootStatus = fs::symlink_status(root, ec);
    if (ec || !fs::is_directory(rootStatus) || fs::is_symlink(rootStatus)) {
        error = "Asset root is not an ordinary directory";
        return false;
    }
    if (!asset_format::isCanonicalPath(documentRelative,
            asset_format::Id::SpriteClipDocument2D)) {
        error = "Sprite clip document path must use canonical .spc suffix";
        return false;
    }
    fs::path documentPath;
    if (!ordinaryFileBelow(root, fs::path(documentRelative), documentPath)) {
        error = "Sprite clip document is missing or linked";
        return false;
    }
    std::vector<unsigned char> bytes;
    if (!readBounded(documentPath, kMaxDocumentBytes, bytes)) {
        error = "Sprite clip document exceeds 8 MiB or changed during read";
        return false;
    }
    auto document = std::make_shared<SpriteClipResource2D>();
    if (!document->loadFromBytes(std::string_view(
            reinterpret_cast<const char*>(bytes.data()), bytes.size()),
            documentRelative)) {
        error = "Sprite clip document cannot be decoded";
        return false;
    }
    std::vector<SpriteClipPageLease2D> pages;
    pages.reserve(document->pagePaths().size());
    resource::TextureLoader loader;
    std::size_t compressedTotal = 0;
    std::uint64_t decodedTotal = 0;
    for (const auto& logical : document->pagePaths()) {
        fs::path physical;
        if (!ordinaryFileBelow(root, fs::path(logical), physical) ||
            physical.extension() != ".png") {
            error = "Atlas PNG is missing, linked or outside asset root: " + logical;
            return false;
        }
        std::vector<unsigned char> image;
        if (!readBounded(physical, kMaxPageBytes, image) ||
            image.size() > kMaxPageTotalBytes - compressedTotal) {
            error = "Atlas PNG exceeds compressed byte budget: " + logical;
            return false;
        }
        compressedTotal += image.size();
        constexpr unsigned char signature[]{137, 80, 78, 71, 13, 10, 26, 10};
        if (image.size() < sizeof(signature) ||
            !std::equal(std::begin(signature), std::end(signature), image.begin())) {
            error = "Atlas page is not PNG: " + logical;
            return false;
        }
        auto found = std::find_if(document->clips().pages.begin(),
            document->clips().pages.end(), [&](const SpriteClipPage2D& page) {
                return page.texturePath == logical;
            });
        if (found == document->clips().pages.end()) {
            error = "Atlas page is absent from document: " + logical;
            return false;
        }
        const std::uint64_t expected =
            std::uint64_t(found->width) * found->height * 4u;
        if (expected > kMaxDecodedPageBytes ||
            expected > kMaxDecodedTotalBytes - decodedTotal) {
            error = "Atlas PNG exceeds decoded pixel budget: " + logical;
            return false;
        }
        const auto pngU32 = [&](std::size_t offset) {
            return (std::uint32_t(image[offset]) << 24) |
                   (std::uint32_t(image[offset + 1]) << 16) |
                   (std::uint32_t(image[offset + 2]) << 8) |
                   std::uint32_t(image[offset + 3]);
        };
        if (image.size() < 24 || pngU32(8) != 13 ||
            image[12] != 'I' || image[13] != 'H' ||
            image[14] != 'D' || image[15] != 'R' ||
            pngU32(16) != found->width ||
            pngU32(20) != found->height) {
            error = "Atlas PNG header differs from document: " + logical;
            return false;
        }
        auto texture = std::dynamic_pointer_cast<resource::ITexture>(
            loader.loadFromBinary(image.data(), image.size()));
        if (!texture || !texture->isLoaded() ||
            texture->getWidth() != found->width ||
            texture->getHeight() != found->height ||
            texture->getFormat() != resource::TextureFormat::RGBA8 ||
            !texture->getMipmapData(0) ||
            texture->getMipmapSize(0) != expected) {
            error = "Atlas PNG decode or dimensions failed: " + logical;
            return false;
        }
        decodedTotal += expected;
        pages.push_back({logical, std::move(texture)});
    }
    outDocument.swap(document);
    outPages.swap(pages);
    error.clear();
    return true;
}

} // namespace ayt::ay2d

#include <AY2DEditor/SpriteClipPackage2D.h>

#include <AY2DEditor/SpriteClipDocument2D.h>
#include <AY2DEditor/SpriteClipRouteDocument2D.h>
#include <AYAssetFormat/AssetFormat.h>

#include <stb_image.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace ayt::ay2d::editor {
namespace {
namespace fs = std::filesystem;
constexpr std::size_t kMaxDocument = 8u * 1024u * 1024u;
constexpr std::size_t kMaxTexture = 16u * 1024u * 1024u;
constexpr std::size_t kMaxTextureTotal = 64u * 1024u * 1024u;
constexpr std::uint64_t kMaxDecodedPage = 128u * 1024u * 1024u;
constexpr std::uint64_t kMaxDecodedTotal = 256u * 1024u * 1024u;

bool ordinaryBelow(const fs::path& root, const fs::path& relative,
                   fs::path& found) {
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

bool readBounded(const fs::path& path, std::size_t maximum,
                 std::vector<std::uint8_t>& bytes) {
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec || size > maximum) return false;
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::vector<std::uint8_t> candidate(static_cast<std::size_t>(size));
    if (!input.read(reinterpret_cast<char*>(candidate.data()),
                    static_cast<std::streamsize>(size)) ||
        input.peek() != std::char_traits<char>::eof() || input.bad())
        return false;
    bytes.swap(candidate);
    return true;
}

} // namespace

bool inspectSpriteClipPackage2D(const fs::path& sourceRoot,
                                const fs::path& documentRelative,
                                SpriteClipPackageReport2D& out,
                                std::string& error) {
    std::error_code ec;
    const auto rootStatus = fs::symlink_status(sourceRoot, ec);
    if (ec || !fs::is_directory(rootStatus) || fs::is_symlink(rootStatus)) {
        error = "asset root is not an ordinary directory";
        return false;
    }
    if (!asset_format::isCanonicalPath(documentRelative.generic_string(),
            asset_format::Id::SpriteClipDocument2D)) {
        error = "sprite clip document must use canonical .spc suffix";
        return false;
    }
    fs::path documentPath;
    if (!ordinaryBelow(sourceRoot, documentRelative, documentPath)) {
        error = "sprite clip document is missing or linked";
        return false;
    }
    std::vector<std::uint8_t> bytes;
    if (!readBounded(documentPath, kMaxDocument, bytes)) {
        error = "sprite clip document exceeds 8 MiB or changed during read";
        return false;
    }
    SpriteClipSet2D set;
    if (!decodeSpriteClipDocument2D(
            std::string_view(reinterpret_cast<const char*>(bytes.data()),
                             bytes.size()), set, &error)) return false;

    SpriteClipPackageReport2D candidate;
    candidate.outputPaths.push_back(documentRelative.generic_string());
    std::size_t totalCompressed = 0;
    std::uint64_t totalDecoded = 0;
    for (const auto& page : set.pages) {
        fs::path physical;
        if (!ordinaryBelow(sourceRoot, fs::path(page.texturePath), physical)) {
            error = "atlas page is missing, linked or outside asset root: " +
                page.texturePath;
            return false;
        }
        auto extension = physical.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
            [](unsigned char value) { return static_cast<char>(std::tolower(value)); });
        if (extension != ".png") {
            error = "atlas page must be PNG: " + page.texturePath;
            return false;
        }
        std::vector<std::uint8_t> image;
        if (!readBounded(physical, kMaxTexture, image) ||
            image.size() > kMaxTextureTotal - totalCompressed) {
            error = "atlas page exceeds compressed byte budget: " + page.texturePath;
            return false;
        }
        totalCompressed += image.size();
        constexpr std::uint8_t kPngSignature[8]{
            137, 80, 78, 71, 13, 10, 26, 10};
        if (image.size() < sizeof(kPngSignature) ||
            !std::equal(std::begin(kPngSignature), std::end(kPngSignature),
                        image.begin())) {
            error = "atlas page is not a PNG: " + page.texturePath;
            return false;
        }
        const std::uint64_t decoded =
            std::uint64_t(page.width) * page.height * 4u;
        if (decoded > kMaxDecodedPage ||
            decoded > kMaxDecodedTotal - totalDecoded) {
            error = "atlas page exceeds decoded pixel budget: " + page.texturePath;
            return false;
        }
        int width = 0, height = 0, channels = 0;
        if (image.empty() || !stbi_info_from_memory(image.data(),
                static_cast<int>(image.size()), &width, &height, &channels) ||
            width != static_cast<int>(page.width) ||
            height != static_cast<int>(page.height)) {
            error = "atlas PNG header differs from document: " + page.texturePath;
            return false;
        }
        auto* pixels = stbi_load_from_memory(image.data(),
            static_cast<int>(image.size()), &width, &height,
            &channels, STBI_rgb_alpha);
        if (!pixels || width != static_cast<int>(page.width) ||
            height != static_cast<int>(page.height)) {
            if (pixels) stbi_image_free(pixels);
            error = "atlas PNG cannot be fully decoded: " + page.texturePath;
            return false;
        }
        stbi_image_free(pixels);
        totalDecoded += decoded;
        candidate.outputPaths.push_back(page.texturePath);
    }
    std::sort(candidate.outputPaths.begin() + 1,
              candidate.outputPaths.end());
    candidate.decodedRgbaBytes = static_cast<std::size_t>(totalDecoded);
    out = std::move(candidate);
    error.clear();
    return true;
}

bool inspectSpriteClipRoutePackage2D(const fs::path& sourceRoot,
                                     const fs::path& routeRelative,
                                     SpriteClipPackageReport2D& out,
                                     std::string& error) {
    if (!asset_format::isCanonicalPath(routeRelative.generic_string(),
            asset_format::Id::SpriteClipRoutes2D)) {
        error = "route document must use canonical .sproutes suffix";
        return false;
    }
    fs::path routePath;
    if (!ordinaryBelow(sourceRoot, routeRelative, routePath)) {
        error = "route document is missing or linked";
        return false;
    }
    std::vector<std::uint8_t> routeBytes;
    if (!readBounded(routePath, 256u * 1024u, routeBytes)) {
        error = "route document exceeds 256 KiB or changed during read";
        return false;
    }
    SpriteClipRouteDocumentData2D route;
    if (!parseSpriteClipRouteDocument2D(
            std::string_view(reinterpret_cast<const char*>(routeBytes.data()),
                             routeBytes.size()), route, &error)) return false;
    if (route.clipDocument.empty()) {
        error = "published route document requires version 2 clipDocument";
        return false;
    }
    SpriteClipPackageReport2D clips;
    if (!inspectSpriteClipPackage2D(sourceRoot, fs::path(route.clipDocument),
                                    clips, error)) return false;
    fs::path clipPath;
    std::vector<std::uint8_t> clipBytes;
    if (!ordinaryBelow(sourceRoot, fs::path(route.clipDocument), clipPath) ||
        !readBounded(clipPath, kMaxDocument, clipBytes)) {
        error = "referenced clip document changed during read";
        return false;
    }
    SpriteClipSet2D set;
    if (!decodeSpriteClipDocument2D(
            std::string_view(reinterpret_cast<const char*>(clipBytes.data()),
                             clipBytes.size()), set, &error)) return false;
    SpriteClipMap2D checked;
    if (!checked.configure(set, std::move(route.routes), &error)) return false;
    SpriteClipPackageReport2D candidate = std::move(clips);
    candidate.outputPaths.push_back(routeRelative.generic_string());
    std::sort(candidate.outputPaths.begin(), candidate.outputPaths.end());
    out = std::move(candidate);
    error.clear();
    return true;
}

} // namespace ayt::ay2d::editor

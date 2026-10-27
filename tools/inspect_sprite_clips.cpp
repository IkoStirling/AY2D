#include <AY2DEditor/SpriteClipDocument2D.h>
#include <AY2DEditor/SpriteClipRouteDocument2D.h>
#include <AYResource/Loader/TextureLoader.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>

namespace {
std::uint32_t bigEndian32(const unsigned char* bytes) {
    return (std::uint32_t(bytes[0]) << 24u) |
           (std::uint32_t(bytes[1]) << 16u) |
           (std::uint32_t(bytes[2]) << 8u) | bytes[3];
}

bool pngDimensions(const std::filesystem::path& path,
                   std::uint32_t& width, std::uint32_t& height) {
    std::ifstream input(path, std::ios::binary);
    std::array<unsigned char, 24> header{};
    if (!input.read(reinterpret_cast<char*>(header.data()), header.size()))
        return false;
    constexpr std::array<unsigned char, 8> signature{
        137, 80, 78, 71, 13, 10, 26, 10};
    for (std::size_t i = 0; i < signature.size(); ++i)
        if (header[i] != signature[i]) return false;
    if (header[12] != 'I' || header[13] != 'H' ||
        header[14] != 'D' || header[15] != 'R') return false;
    width = bigEndian32(header.data() + 16);
    height = bigEndian32(header.data() + 20);
    return width != 0 && height != 0;
}

bool readBounded(const std::filesystem::path& path, std::uintmax_t maximum,
                 std::string& out) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > maximum) return false;
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::string candidate(static_cast<std::size_t>(size), '\0');
    if (!input.read(candidate.data(), static_cast<std::streamsize>(size)) ||
        input.peek() != std::char_traits<char>::eof() || input.bad()) return false;
    out.swap(candidate);
    return true;
}

bool validatePages(const ayt::ay2d::SpriteClipSet2D& set,
                   const std::filesystem::path& root) {
    std::error_code ec;
    ayt::resource::TextureLoader decoder;
    for (const auto& page : set.pages) {
        const auto physical = std::filesystem::canonical(root / page.texturePath, ec);
        if (ec) {
            std::cerr << "missing PNG page: " << page.texturePath << '\n';
            return false;
        }
        const auto relative = std::filesystem::relative(physical, root, ec);
        if (ec || relative.empty() || relative.is_absolute() ||
            *relative.begin() == "..") {
            std::cerr << "PNG page escapes asset root: "
                      << page.texturePath << '\n';
            return false;
        }
        std::uint32_t width = 0, height = 0;
        if (!pngDimensions(physical, width, height) ||
            width != page.width || height != page.height) {
            std::cerr << "missing or mismatched PNG page: "
                      << page.texturePath << '\n';
            return false;
        }
        const auto decoded = std::dynamic_pointer_cast<ayt::resource::Texture>(
            decoder.load(physical.string()));
        if (!decoded || decoded->getWidth() != width ||
            decoded->getHeight() != height) {
            std::cerr << "invalid PNG pixel data: " << page.texturePath << '\n';
            return false;
        }
    }
    return true;
}

bool loadRoutes(const std::filesystem::path& routePath,
                const std::filesystem::path& manifestPath,
                const std::filesystem::path& root,
                const ayt::ay2d::SpriteClipSet2D& set,
                ayt::ay2d::SpriteClipMap2D& map,
                bool requireBound = false) {
    if (requireBound) {
        std::error_code ec;
        const auto physical = std::filesystem::canonical(routePath, ec);
        const auto relative = ec ? std::filesystem::path{} :
            std::filesystem::relative(physical, root, ec);
        if (ec || relative.empty() || relative.is_absolute() ||
            *relative.begin() == "..") {
            std::cerr << "route document escapes asset root\n";
            return false;
        }
    }
    std::string routeSource;
    if (!readBounded(routePath, 256u * 1024u, routeSource)) {
        std::cerr << "cannot read bounded routes\n";
        return false;
    }
    ayt::ay2d::editor::SpriteClipRouteDocumentData2D routeData;
    std::string error;
    if (!ayt::ay2d::editor::parseSpriteClipRouteDocument2D(
            routeSource, routeData, &error)) {
        std::cerr << "invalid routes: " << error << '\n';
        return false;
    }
    if (requireBound && routeData.clipDocument.empty()) {
        std::cerr << "complete variant check requires bound routes\n";
        return false;
    }
    if (!routeData.clipDocument.empty()) {
        std::error_code ec;
        const auto manifest = std::filesystem::canonical(manifestPath, ec);
        const auto relative = ec ? std::filesystem::path{} :
            std::filesystem::relative(manifest, root, ec);
        if (ec || relative.generic_string() != routeData.clipDocument) {
            std::cerr << "route document references another clip manifest\n";
            return false;
        }
    }
    if (!ayt::ay2d::editor::decodeSpriteClipRouteDocument2D(
            routeSource, set, map, &error)) {
        std::cerr << "invalid routes: " << error << '\n';
        return false;
    }
    return true;
}
} // namespace

int main(int argc, char** argv) {
    const bool fullVariant = argc == 8 &&
        std::string_view(argv[4]) == "--variant";
    const bool hasRoutes = argc == 4 || argc == 6 || fullVariant;
    const bool compareArt = argc == 5 || argc == 6;
    if ((argc != 3 && argc != 4 && argc != 5 && argc != 6 && !fullVariant) ||
        (compareArt && std::string_view(argv[hasRoutes ? 4 : 3]) !=
            "--art-swap-with")) {
        std::cerr << "usage: AY2D_SpriteClipInspect <manifest.spc> <asset-root> [routes.sproutes] [--art-swap-with <other.spc>]\n"
                     "   or: AY2D_SpriteClipInspect <source.spc> <source-root> <source.sproutes> --variant <variant.spc> <variant-root> <variant.sproutes>\n";
        return 2;
    }
    std::string source;
    if (!readBounded(argv[1], 8u * 1024u * 1024u, source)) {
        std::cerr << "cannot read bounded manifest\n";
        return 1;
    }
    ayt::ay2d::SpriteClipSet2D set;
    std::string error;
    if (!ayt::ay2d::editor::decodeSpriteClipDocument2D(source, set, &error)) {
        std::cerr << "invalid manifest: " << error << '\n';
        return 1;
    }
    std::error_code ec;
    const std::filesystem::path root = std::filesystem::canonical(argv[2], ec);
    if (ec || !std::filesystem::is_directory(root)) {
        std::cerr << "invalid asset root\n";
        return 1;
    }
    if (!validatePages(set, root)) return 1;
    std::size_t frames = 0, onceClips = 0, cues = 0, sockets = 0;
    for (const auto& clip : set.clips) {
        onceClips += !clip.loop;
        frames += clip.frames.size();
        for (const auto& frame : clip.frames) {
            cues += frame.cues.size();
            sockets += frame.sockets.size();
        }
    }
    std::size_t routes = 0;
    ayt::ay2d::SpriteClipMap2D sourceMap;
    if (hasRoutes) {
        if (!loadRoutes(argv[3], argv[1], root, set, sourceMap,
                        fullVariant)) return 1;
        routes = sourceMap.size();
    }
    if (compareArt) {
        std::string otherSource;
        if (!readBounded(argv[hasRoutes ? 5 : 4],
                         8u * 1024u * 1024u, otherSource)) {
            std::cerr << "cannot read bounded art-swap manifest\n";
            return 1;
        }
        ayt::ay2d::SpriteClipSet2D other;
        if (!ayt::ay2d::editor::decodeSpriteClipDocument2D(
                otherSource, other, &error) ||
            !ayt::ay2d::spriteClipArtSwapCompatible2D(set, other, &error)) {
            std::cerr << "art-swap incompatible: " << error << '\n';
            return 1;
        }
    }
    if (fullVariant) {
        std::string variantSource;
        if (!readBounded(argv[5], 8u * 1024u * 1024u, variantSource)) {
            std::cerr << "cannot read bounded variant manifest\n";
            return 1;
        }
        ayt::ay2d::SpriteClipSet2D variant;
        if (!ayt::ay2d::editor::decodeSpriteClipDocument2D(
                variantSource, variant, &error) ||
            !ayt::ay2d::spriteClipArtSwapCompatible2D(set, variant, &error)) {
            std::cerr << "variant art incompatible: " << error << '\n';
            return 1;
        }
        const auto variantRoot = std::filesystem::canonical(argv[6], ec);
        if (ec || !std::filesystem::is_directory(variantRoot)) {
            std::cerr << "invalid variant asset root\n";
            return 1;
        }
        if (!validatePages(variant, variantRoot)) return 1;
        ayt::ay2d::SpriteClipMap2D variantMap;
        if (!loadRoutes(argv[7], argv[5], variantRoot,
                        variant, variantMap, true)) return 1;
        if (!sourceMap.sameRoutes(variantMap)) {
            std::cerr << "variant action routes differ\n";
            return 1;
        }
    }
    std::cout << "valid sprite clips: " << set.clips.size() << " clips, "
              << frames << " frames, " << set.pages.size() << " pages, "
              << onceClips << " once clips, " << cues << " cues, "
              << sockets << " sockets";
    if (hasRoutes) std::cout << ", " << routes << " routes";
    if (compareArt) std::cout << ", art-swap compatible";
    if (fullVariant) std::cout << ", complete variant compatible";
    std::cout << '\n';
    return 0;
}

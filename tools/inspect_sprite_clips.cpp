#include <AY2DEditor/SpriteClipDocument2D.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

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
} // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: AY2D_SpriteClipInspect <manifest.json> <asset-root>\n";
        return 2;
    }
    std::ifstream input(argv[1], std::ios::binary);
    if (!input) {
        std::cerr << "cannot read manifest\n";
        return 1;
    }
    const std::string source(std::istreambuf_iterator<char>{input}, {});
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
    for (const auto& page : set.pages) {
        const auto physical = std::filesystem::canonical(root / page.texturePath, ec);
        if (ec) {
            std::cerr << "missing PNG page: " << page.texturePath << '\n';
            return 1;
        }
        const auto relative = std::filesystem::relative(physical, root, ec);
        if (ec || relative.empty() || relative.is_absolute() ||
            *relative.begin() == "..") {
            std::cerr << "PNG page escapes asset root: "
                      << page.texturePath << '\n';
            return 1;
        }
        std::uint32_t width = 0, height = 0;
        if (!pngDimensions(physical, width, height) ||
            width != page.width || height != page.height) {
            std::cerr << "missing or mismatched PNG page: "
                      << page.texturePath << '\n';
            return 1;
        }
    }
    std::size_t frames = 0;
    for (const auto& clip : set.clips) frames += clip.frames.size();
    std::cout << "valid sprite clips: " << set.clips.size() << " clips, "
              << frames << " frames, " << set.pages.size() << " pages\n";
    return 0;
}

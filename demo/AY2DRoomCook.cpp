#include <AY2DEditor/RoomAssemblyCook2D.h>
#include <AY2DEditor/RoomAssemblyDocument2D.h>
#include <AYAssetFormat/AssetFormat.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace ayt::ay2d;
using namespace ayt::ay2d::editor;

int main(int argc, char** argv) {
    if (argc != 3
        || !ayt::asset_format::matchesPath(
            argc > 1 ? argv[1] : "", ayt::asset_format::Id::RoomAssembly2D)
        || !ayt::asset_format::matchesPath(
            argc > 2 ? argv[2] : "", ayt::asset_format::Id::RoomAssemblyCooked2D)) {
        std::cerr << "usage: AY2D_RoomCook input.ayrooms.json output.rmb\n";
        return 2;
    }
    const std::filesystem::path output(argv[2]);
    auto temporary = output;
    temporary += ".tmp";
    std::error_code ec;
    if (std::filesystem::exists(output, ec)
        || ec || std::filesystem::exists(temporary, ec) || ec) {
        std::cerr << "output or temporary file already exists\n";
        return 2;
    }
    std::ifstream input(argv[1], std::ios::binary | std::ios::ate);
    if (!input) { std::cerr << "cannot open input\n"; return 2; }
    const std::streamoff length = input.tellg();
    if (length < 0 || length > 4 * 1024 * 1024) {
        std::cerr << "input exceeds 4 MiB\n";
        return 2;
    }
    input.seekg(0);
    std::string json(static_cast<std::size_t>(length), '\0');
    if (!input.read(json.data(), length)
        || input.peek() != std::char_traits<char>::eof() || input.bad()) {
        std::cerr << "input changed during read\n";
        return 2;
    }
    RoomAssemblyConfig2D config;
    std::string error;
    if (!loadRoomAssemblyDocument2D(json, config, error)) {
        std::cerr << "invalid recipe: " << error << '\n';
        return 2;
    }
    const std::array<std::uint64_t, 1> seeds{config.seed};
    const auto audit = auditRoomAssemblySeeds2D(config, seeds);
    if (!audit.valid) {
        std::cerr << "seed audit failed: " << audit.diagnostic << '\n';
        return 2;
    }
    std::vector<std::uint8_t> bytes;
    if (!encodeRoomAssemblyCooked2D(config, bytes, error)) {
        std::cerr << "cannot cook recipe: " << error << '\n';
        return 2;
    }
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file || !file.write(
                reinterpret_cast<const char*>(bytes.data()),
                static_cast<std::streamsize>(bytes.size())) || !file.flush()) {
            file.close();
            std::filesystem::remove(temporary, ec);
            std::cerr << "cannot write cooked recipe\n";
            return 2;
        }
    }
    std::filesystem::rename(temporary, output, ec);
    if (ec) {
        std::filesystem::remove(temporary, ec);
        std::cerr << "cannot publish cooked recipe\n";
        return 2;
    }
    std::cout << "cooked " << bytes.size() << " bytes  identity "
              << audit.seeds.front().generationId << '\n';
    return 0;
}

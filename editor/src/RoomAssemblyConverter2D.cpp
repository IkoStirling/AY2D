#include <AY2DEditor/RoomAssemblyConverter2D.h>

#include <AY2DEditor/RoomAssemblyCook2D.h>
#include <AY2DEditor/RoomAssemblyDocument2D.h>
#include <AYAssetFormat/AssetFormat.h>
#include <AYIO/File.h>
#include <AYStorage/Guid.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace ayt::resource {

ConversionResult RoomAssemblyConverter2D::convert() {
    namespace fs = std::filesystem;
    const fs::path source = fs::weakly_canonical(fs::u8path(_source));
    const fs::path root = _root.empty() ? source.parent_path()
        : fs::weakly_canonical(fs::u8path(_root));
    const auto relative = source.lexically_relative(root);
    if (relative.empty() || relative.is_absolute()
        || !ayt::asset_format::matchesPath(relative.generic_string(),
            ayt::asset_format::Id::RoomAssembly2D))
        throw std::runtime_error("room recipe is outside the asset root or has wrong suffix");
    for (const auto& part : relative)
        if (part == ".." || part == ".")
            throw std::runtime_error("room recipe is outside the asset root");
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(source, ec)) || ec
        || fs::file_size(source, ec) > 4 * 1024 * 1024 || ec)
        throw std::runtime_error("room recipe must be an ordinary file of at most 4 MiB");
    std::ifstream input(source, std::ios::binary | std::ios::ate);
    const std::streamoff length = input
        ? static_cast<std::streamoff>(input.tellg()) : -1;
    if (length < 0 || length > 4 * 1024 * 1024)
        throw std::runtime_error("room recipe changed size or cannot be opened");
    input.seekg(0);
    std::string json(static_cast<std::size_t>(length), '\0');
    if (!input.read(json.data(), length)
        || input.peek() != std::char_traits<char>::eof() || input.bad())
        throw std::runtime_error("room recipe changed during read");
    ayt::ay2d::RoomAssemblyConfig2D config;
    std::string error;
    if (!ayt::ay2d::editor::loadRoomAssemblyDocument2D(json, config, error))
        throw std::runtime_error("invalid room recipe: " + error);
    const std::array<std::uint64_t, 1> seeds{config.seed};
    const auto audit = ayt::ay2d::auditRoomAssemblySeeds2D(config, seeds);
    if (!audit.valid)
        throw std::runtime_error("room seed audit failed: " + audit.diagnostic);
    std::vector<std::uint8_t> bytes;
    if (!ayt::ay2d::editor::encodeRoomAssemblyCooked2D(config, bytes, error))
        throw std::runtime_error("room recipe cook failed: " + error);
    const auto sourceText = relative.generic_string();
    const auto match = ayt::asset_format::matchPath(sourceText);
    const auto outputName = ayt::asset_format::appendSuffix(
        std::string_view(sourceText).substr(0, sourceText.size() - match->suffix.size()),
        ayt::asset_format::Id::RoomAssemblyCooked2D);
    if (!_output.empty()) {
        const fs::path output = fs::u8path(_output) / fs::u8path(outputName);
        fs::create_directories(output.parent_path());
        if (!ayt::io::File::atomicWrite(output.string(), bytes.data(), bytes.size()))
            throw std::runtime_error("room recipe output write failed");
    }
    ConversionResult result;
    result.importerContractTag = "room-assembly-cooked-v1";
    ConversionResult::ConvertedResource resource;
    resource.path = outputName;
    resource.type = "RoomAssembly2D";
    resource.size = bytes.size();
    resource.guid = ayt::storage::Guid::computeFromData(bytes.data(), bytes.size());
    result.resources.push_back(std::move(resource));
    return result;
}

} // namespace ayt::resource

#include <AY2DEditor/RoomAssemblyCookTree2D.h>

#include <AY2DEditor/RoomAssemblyCook2D.h>
#include <AY2DEditor/RoomAssemblyDocument2D.h>
#include <AYAssetFormat/AssetFormat.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ayt::ay2d::editor {
namespace {
namespace fs = std::filesystem;

constexpr std::size_t kMaxRecipes = 512;
constexpr std::size_t kMaxTotalBytes = 64 * 1024 * 1024;
constexpr std::size_t kMaxSourceBytes = 4 * 1024 * 1024;

struct CookedFile {
    fs::path relativeOutput;
    std::vector<std::uint8_t> bytes;
};

bool readSource(const fs::path& path, std::string& bytes,
                std::string& error) {
    std::error_code ec;
    const auto status = fs::symlink_status(path, ec);
    if (ec || !fs::is_regular_file(status)) {
        error = "room recipe must be an ordinary file";
        return false;
    }
    const auto length = fs::file_size(path, ec);
    if (ec || length > kMaxSourceBytes) {
        error = "room recipe exceeds 4 MiB";
        return false;
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) { error = "cannot open room recipe"; return false; }
    std::string candidate(static_cast<std::size_t>(length), '\0');
    if (!input.read(candidate.data(), static_cast<std::streamsize>(length))
        || input.peek() != std::char_traits<char>::eof() || input.bad()) {
        error = "room recipe changed during read";
        return false;
    }
    bytes = std::move(candidate);
    return true;
}

bool portableRelative(const fs::path& path) {
    if (path.empty() || path.is_absolute() || path.has_root_name()) return false;
    for (const auto& part : path)
        if (part == "." || part == "..") return false;
    return true;
}

bool absentPath(const fs::path& path) {
    std::error_code error;
    const auto status = fs::symlink_status(path, error);
    if (error == std::errc::no_such_file_or_directory) return true;
    return !error && status.type() == fs::file_type::not_found;
}

} // namespace

bool cookRoomAssemblyTree2D(const fs::path& sourceRoot,
                            const fs::path& outputRoot,
                            RoomAssemblyCookTreeReport2D& report,
                            std::string& error) {
    try {
        std::error_code ec;
        if (!fs::is_directory(fs::symlink_status(sourceRoot, ec)) || ec) {
            error = "source root must be an ordinary directory";
            return false;
        }
        if (outputRoot.empty() || !absentPath(outputRoot)) {
            error = "output directory already exists or is invalid";
            return false;
        }
        const auto outputParent = outputRoot.parent_path().empty()
            ? fs::path(".") : outputRoot.parent_path();
        if (!fs::is_directory(outputParent)) {
            error = "output parent directory does not exist";
            return false;
        }
        auto temporary = outputRoot;
        temporary += ".tmp";
        if (!absentPath(temporary)) {
            error = "temporary output directory already exists";
            return false;
        }
        const auto canonicalSource = fs::canonical(sourceRoot);
        std::vector<fs::path> sources;
        fs::recursive_directory_iterator it(canonicalSource, ec), end;
        for (; !ec && it != end; it.increment(ec)) {
            const auto status = it->symlink_status(ec);
            if (ec || fs::is_symlink(status)) {
                error = "source tree contains an unreadable or linked entry";
                return false;
            }
            if (!fs::is_regular_file(status)) continue;
            if (!asset_format::matchesPath(it->path().generic_string(),
                                           asset_format::Id::RoomAssembly2D))
                continue;
            if (!asset_format::isCanonicalPath(it->path().generic_string(),
                                               asset_format::Id::RoomAssembly2D)) {
                error = "room recipe path must use canonical .ayrooms.json";
                return false;
            }
            sources.push_back(it->path());
            if (sources.size() > kMaxRecipes) {
                error = "room recipe count exceeds 512";
                return false;
            }
        }
        if (ec) { error = "cannot scan room recipe tree"; return false; }
        if (sources.empty()) { error = "source tree has no room recipes"; return false; }
        std::sort(sources.begin(), sources.end());
        std::vector<CookedFile> cooked;
        cooked.reserve(sources.size());
        RoomAssemblyCookTreeReport2D candidate;
        std::size_t totalSourceBytes = 0;
        for (const auto& source : sources) {
            const auto relative = source.lexically_relative(canonicalSource);
            if (!portableRelative(relative)) {
                error = "room recipe escapes source root";
                return false;
            }
            std::string json;
            if (!readSource(source, json, error)) {
                error = relative.generic_string() + ": " + error;
                return false;
            }
            if (json.size() > kMaxTotalBytes - totalSourceBytes) {
                error = "combined room source exceeds 64 MiB";
                return false;
            }
            totalSourceBytes += json.size();
            RoomAssemblyConfig2D config;
            if (!loadRoomAssemblyDocument2D(json, config, error)) {
                error = relative.generic_string() + ": " + error;
                return false;
            }
            const std::array<std::uint64_t, 1> seeds{config.seed};
            const auto audit = auditRoomAssemblySeeds2D(config, seeds);
            if (!audit.valid) {
                error = relative.generic_string()
                    + ": room seed audit failed: " + audit.diagnostic;
                return false;
            }
            CookedFile entry;
            if (!encodeRoomAssemblyCooked2D(config, entry.bytes, error)) {
                error = relative.generic_string() + ": " + error;
                return false;
            }
            if (entry.bytes.size() > kMaxTotalBytes - candidate.cookedBytes) {
                error = "combined cooked rooms exceed 64 MiB";
                return false;
            }
            candidate.cookedBytes += entry.bytes.size();
            const auto sourceName = relative.generic_string();
            const auto matched = asset_format::matchPath(sourceName);
            entry.relativeOutput = fs::path(asset_format::appendSuffix(
                std::string_view(sourceName).substr(0, sourceName.size()
                    - matched->suffix.size()),
                asset_format::Id::RoomAssemblyCooked2D));
            if (!portableRelative(entry.relativeOutput)) {
                error = "cooked room path is not portable";
                return false;
            }
            candidate.cookedPaths.push_back(entry.relativeOutput.generic_string());
            cooked.push_back(std::move(entry));
        }
        candidate.recipeCount = cooked.size();
        fs::create_directory(temporary);
        try {
            for (const auto& entry : cooked) {
                const auto destination = temporary / entry.relativeOutput;
                fs::create_directories(destination.parent_path());
                std::ofstream output(destination, std::ios::binary | std::ios::trunc);
                if (!output || !output.write(
                        reinterpret_cast<const char*>(entry.bytes.data()),
                        static_cast<std::streamsize>(entry.bytes.size()))
                    || !output.flush())
                    throw std::runtime_error("cannot write cooked room tree");
                output.close();
                if (!output)
                    throw std::runtime_error("cannot close cooked room tree");
            }
            fs::rename(temporary, outputRoot);
        } catch (...) {
            std::error_code cleanupError;
            if (fs::is_directory(fs::symlink_status(temporary, cleanupError))
                && !cleanupError)
                fs::remove_all(temporary, cleanupError);
            throw;
        }
        report = std::move(candidate);
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

} // namespace ayt::ay2d::editor

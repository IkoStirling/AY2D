#include <AY2DEditor/ParametricSpritePackage2D.h>

#include <AY2DEditor/ParametricSpriteDocument2D.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>
#include <stb_image.h>

namespace ayt::ay2d::editor {
namespace {
namespace fs=std::filesystem;
constexpr std::size_t kMaximumDocumentBytes=4u*1024u*1024u;
constexpr std::size_t kMaximumTextureBytes=16u*1024u*1024u;
constexpr std::size_t kMaximumTotalBytes=64u*1024u*1024u;
constexpr std::size_t kMaximumDecodedTextureBytes=64u*1024u*1024u;
constexpr std::size_t kMaximumDecodedTotalBytes=128u*1024u*1024u;

struct File { fs::path relative; std::vector<std::uint8_t> bytes; };

bool safeRelative(const fs::path& path) {
    if (path.empty() || path.is_absolute() || path.has_root_name() ||
        path.has_root_directory()) return false;
    for (const auto& part:path)
        if (part.empty() || part=="." || part=="..") return false;
    const auto text=path.generic_string();
    return !text.empty() && text.find(':')==std::string::npos &&
        text.front()!='/' && text.back()!='/';
}
bool absent(const fs::path& path) {
    std::error_code ec;
    const auto status=fs::symlink_status(path,ec);
    return ec==std::errc::no_such_file_or_directory ||
        (!ec && status.type()==fs::file_type::not_found);
}
bool ordinaryBelow(const fs::path& root,const fs::path& relative,
                   fs::path& found,std::string& error) {
    if (!safeRelative(relative)) {
        error="asset path must be project-relative"; return false;
    }
    fs::path current=root;
    std::error_code ec;
    for (const auto& part:relative) {
        current/=part;
        const auto status=fs::symlink_status(current,ec);
        if (ec || fs::is_symlink(status)) {
            error="asset path contains an unreadable or linked entry";
            return false;
        }
    }
    if (!fs::is_regular_file(fs::symlink_status(current,ec)) || ec) {
        error="asset is not an ordinary file"; return false;
    }
    found=std::move(current);
    return true;
}
bool readBounded(const fs::path& path,std::size_t maximum,
                 std::vector<std::uint8_t>& out,std::string& error) {
    std::error_code ec;
    const auto length=fs::file_size(path,ec);
    if (ec || length>maximum) {
        error="asset exceeds size limit"; return false;
    }
    std::ifstream input(path,std::ios::binary);
    if (!input) { error="cannot open asset"; return false; }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));
    if (!input.read(reinterpret_cast<char*>(bytes.data()),
                    static_cast<std::streamsize>(length)) ||
        input.peek()!=std::char_traits<char>::eof() || input.bad()) {
        error="asset changed during read"; return false;
    }
    out.swap(bytes);
    return true;
}
void writeFile(const fs::path& path,const std::vector<std::uint8_t>& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path,std::ios::binary|std::ios::trunc);
    if (!output || !output.write(reinterpret_cast<const char*>(bytes.data()),
                                 static_cast<std::streamsize>(bytes.size())) ||
        !output.flush())
        throw std::runtime_error("cannot write packaged asset");
}
bool validateTexture(const fs::path& relative,
                     const std::vector<std::uint8_t>& bytes,
                     std::size_t& decodedBytes,std::string& error) {
    auto extension=relative.extension().string();
    std::transform(extension.begin(),extension.end(),extension.begin(),
        [](unsigned char value) { return static_cast<char>(std::tolower(value)); });
    if (extension!=".png" && extension!=".jpg" &&
        extension!=".jpeg" && extension!=".bmp" && extension!=".tga") {
        error="puppet texture format is not a supported loose image";
        return false;
    }
    int width=0,height=0,channels=0;
    if (bytes.empty() || !stbi_info_from_memory(bytes.data(),
            static_cast<int>(bytes.size()),&width,&height,&channels) ||
        width<=0 || height<=0 ||
        std::uint64_t(width)*std::uint64_t(height)*4u>
            kMaximumDecodedTextureBytes) {
        error="puppet texture dimensions or header are invalid";
        return false;
    }
    auto* pixels=stbi_load_from_memory(bytes.data(),
        static_cast<int>(bytes.size()),&width,&height,&channels,STBI_rgb_alpha);
    if (!pixels) {
        error="puppet texture cannot be fully decoded";
        return false;
    }
    if (width<=0 || height<=0 ||
        std::uint64_t(width)*std::uint64_t(height)*4u>
            kMaximumDecodedTextureBytes) {
        stbi_image_free(pixels);
        error="decoded puppet texture exceeds its pixel budget";
        return false;
    }
    stbi_image_free(pixels);
    decodedBytes=std::size_t(width)*std::size_t(height)*4u;
    return true;
}

bool preparePackage(const fs::path& sourceRoot,
                    const fs::path& documentRelative,
                    std::vector<File>& files,
                    ParametricSpritePackageReport2D& candidate,
                    std::string& error) {
    std::error_code ec;
    const auto rootStatus=fs::symlink_status(sourceRoot,ec);
    if (ec || !fs::is_directory(rootStatus) || fs::is_symlink(rootStatus))
        throw std::runtime_error("source root must be an ordinary directory");
    fs::path documentPath;
    if (!ordinaryBelow(sourceRoot,documentRelative,documentPath,error)) return false;
    std::vector<std::uint8_t> documentBytes;
    if (!readBounded(documentPath,kMaximumDocumentBytes,documentBytes,error)) return false;
    ParametricSpriteRig2D rig;
    if (!loadParametricSpriteDocument2D(
            std::string(documentBytes.begin(),documentBytes.end()),rig,error)) return false;
    std::string canonical;
    if (!saveParametricSpriteDocument2D(rig,canonical,error)) return false;
    std::set<std::string> textures;
    for (std::size_t i=0;i<rig.layerCount();++i) {
        const auto& layer=rig.layer(i);
        textures.insert(layer.texturePath);
        if (!layer.maskTexturePath.empty())
            textures.insert(layer.maskTexturePath);
        for (const auto& variant:layer.variants)
            textures.insert(variant.texturePath);
    }
    files.clear();
    files.reserve(textures.size()+1);
    files.push_back({documentRelative,
        std::vector<std::uint8_t>(canonical.begin(),canonical.end())});
    std::size_t total=files.front().bytes.size();
    candidate={};
    for (const auto& texture:textures) {
        const fs::path relative(texture);
        if (relative==documentRelative)
            throw std::runtime_error("texture conflicts with document path");
        fs::path source;
        if (!ordinaryBelow(sourceRoot,relative,source,error)) return false;
        File file{relative,{}};
        if (!readBounded(source,kMaximumTextureBytes,file.bytes,error)) return false;
        if (file.bytes.empty() || file.bytes.size()>kMaximumTotalBytes-total)
            throw std::runtime_error("texture empty or package exceeds 64 MiB");
        std::size_t decodedBytes=0;
        if (!validateTexture(relative,file.bytes,decodedBytes,error)) return false;
        if (decodedBytes>kMaximumDecodedTotalBytes-candidate.decodedRgbaBytes)
            throw std::runtime_error("decoded puppet textures exceed 128 MiB");
        candidate.decodedRgbaBytes+=decodedBytes;
        total+=file.bytes.size();
        candidate.outputPaths.push_back(relative.generic_string());
        files.push_back(std::move(file));
    }
    candidate.outputPaths.push_back(documentRelative.generic_string());
    std::sort(candidate.outputPaths.begin(),candidate.outputPaths.end());
    candidate.textureCount=textures.size();
    candidate.totalBytes=total;
    return true;
}
}

bool inspectParametricSpritePackage2D(const fs::path& sourceRoot,
                                     const fs::path& documentRelative,
                                     ParametricSpritePackageReport2D& report,
                                     std::string& error) {
    try {
        std::vector<File> files;
        ParametricSpritePackageReport2D candidate;
        if (!preparePackage(sourceRoot,documentRelative,files,candidate,error))
            return false;
        report=std::move(candidate);
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        error=exception.what();
        return false;
    }
}

bool packageParametricSprite2D(const fs::path& sourceRoot,
                               const fs::path& documentRelative,
                               const fs::path& outputRoot,
                               ParametricSpritePackageReport2D& report,
                               std::string& error) {
    fs::path temporary;
    bool createdTemporary=false;
    try {
        std::error_code ec;
        const auto rootStatus=fs::symlink_status(sourceRoot,ec);
        if (ec || !fs::is_directory(rootStatus) || fs::is_symlink(rootStatus))
            throw std::runtime_error("source root must be an ordinary directory");
        if (outputRoot.empty() || !absent(outputRoot))
            throw std::runtime_error("output directory already exists");
        const auto outputParent=outputRoot.parent_path().empty()
            ? fs::path(".") : outputRoot.parent_path();
        if (!fs::is_directory(outputParent))
            throw std::runtime_error("output parent directory does not exist");
        temporary=outputRoot;
        temporary+=".tmp";
        if (!absent(temporary))
            throw std::runtime_error("temporary output directory already exists");
        std::vector<File> files;
        ParametricSpritePackageReport2D candidate;
        if (!preparePackage(sourceRoot,documentRelative,files,candidate,error))
            return false;
        if (!fs::create_directory(temporary))
            throw std::runtime_error("temporary output directory appeared");
        createdTemporary=true;
        for (const auto& file:files)
            writeFile(temporary/file.relative,file.bytes);
        fs::rename(temporary,outputRoot);
        createdTemporary=false;
        report=std::move(candidate);
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        error=exception.what();
        if (createdTemporary) {
            std::error_code ignored;
            fs::remove_all(temporary,ignored);
        }
        return false;
    }
}
} // namespace ayt::ay2d::editor

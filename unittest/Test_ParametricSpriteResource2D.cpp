#include <AY2D/ParametricSpriteResource2D.h>
#include <AY2D/ParametricSpriteCodec2D.h>
#include <AY2DEditor/ParametricSpriteDocument2D.h>
#include <AYResource/ResourceManager.h>
#include <AYResource/ResourceRegistry.h>
#include <AYStorage/IPackageReader.h>
#include <AYStorage/IPackageWriter.h>
#include <AYTest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace ayt::ay2d;
namespace fs = std::filesystem;

namespace {

std::string authoredDocument() {
    ParametricSpriteRig2D rig;
    PuppetLayer2D face;
    face.name = "face";
    face.texturePath = "textures/base.png";
    face.maskTexturePath = "textures/mask.png";
    face.variants.push_back({0, 0.5f, "textures/blink.png"});
    PuppetLayer2D shadow;
    shadow.name = "shadow";
    shadow.texturePath = "textures/base.png";
    if (!rig.load({{"blink", 0, 0, 1}}, {face, shadow})) return {};
    std::string bytes, error;
    if (!editor::saveParametricSpriteDocument2D(rig, bytes, error)) return {};
    return bytes;
}

} // namespace

TEST_SUITE(ParametricSpriteResource2DTests)

TEST_CASE(loose_and_pak_bytes_preserve_validated_rig_and_texture_identity)
{
    const auto bytes = authoredDocument();
    CHECK_FALSE(bytes.empty());
    if (bytes.empty()) return;

    ParametricSpriteResource2D resource;
    CHECK(resource.loadFromBytes(bytes, "avatars/face.pup"));
    CHECK(resource.rig().layerCount() == 2);
    CHECK(resource.texturePaths().size() == 3);
    CHECK(resource.texturePaths()[0] == "textures/base.png");
    CHECK(resource.texturePaths()[1] == "textures/blink.png");
    CHECK(resource.texturePaths()[2] == "textures/mask.png");
    CHECK(resource.sizeInBytes() == bytes.size());
    auto retained = resource.rig();
    CHECK_FALSE(resource.loadFromBytes("{", "avatars/face.pup"));
    CHECK_FALSE(resource.loadFromBytes(bytes, "avatars/face.txt"));
    CHECK(resource.rig().layerCount() == 2);
    CHECK(resource.unload());
    CHECK(resource.rig().layerCount() == 0);
    CHECK(resource.texturePaths().empty());
    CHECK(retained.layerCount() == 2);

    ParametricSpriteRig2D candidate;
    std::string error;
    CHECK(decodeParametricSpriteDocument2D(bytes, candidate, error));
    CHECK(candidate.layerCount() == 2);
    CHECK_FALSE(decodeParametricSpriteDocument2D("{", candidate, error));
    CHECK(candidate.layerCount() == 2);

    const auto unique = std::chrono::steady_clock::now()
        .time_since_epoch().count();
    const auto root = fs::temp_directory_path() /
        ("ay-puppet-resource-" + std::to_string(unique));
    fs::create_directories(root);
    struct Cleanup {
        fs::path root;
        ~Cleanup() { std::error_code ignored; fs::remove_all(root, ignored); }
    } cleanup{root};
    const auto loosePath = root / "face.pup";
    const auto pakPath = root / "avatars.pak";
    {
        std::ofstream out(loosePath, std::ios::binary);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        CHECK(out.good());
    }
    CHECK(registerParametricSpriteResource2D());
    CHECK(ayt::resource::ResourceRegistry::getTypeFromPath(
        loosePath.string()) == "ParametricSpriteDocument2D");
    auto loose = ayt::resource::ResourceManager::instance()
        .load<ParametricSpriteResource2D>(loosePath.string());
    CHECK(loose != nullptr);
    CHECK(loose && loose->rig().layerCount() == 2);
    ayt::resource::ResourceManager::instance().unloadResource(
        loosePath.string());

    auto writer = ayt::storage::IPackageWriter::create(pakPath.string());
    CHECK(writer != nullptr);
    if (!writer) return;
    CHECK(writer->addData(bytes.data(), bytes.size(), "avatars/face.pup"));
    CHECK(writer->flush());
    writer.reset();
    auto reader = ayt::storage::IPackageReader::open(pakPath.string());
    CHECK(reader != nullptr);
    if (!reader) return;
    const auto packed = reader->read("avatars/face.pup");
    ParametricSpriteResourceLoader2D loader;
    CHECK(loader.canLoad("avatars/face.pup"));
    CHECK_FALSE(loader.canLoad("avatars/face.txt"));
    auto fromPak = std::dynamic_pointer_cast<ParametricSpriteResource2D>(
        loader.loadFromBinary(packed.data(), packed.size()));
    CHECK(fromPak != nullptr);
    CHECK(fromPak && fromPak->rig().layerCount() == 2);
    CHECK(fromPak && fromPak->texturePaths().size() == 3);
    CHECK(loader.loadFromBinary(nullptr, 1) == nullptr);
    std::vector<ParametricSpriteTextureLease2D> leases{{"keep", {}}};
    auto& manager = ayt::resource::ResourceManager::instance();
    manager.unloadAll();
    manager.setDatabase({});
    CHECK(fromPak && !acquireParametricSpriteTextures2D(
        manager, *fromPak, root.string(), leases, error));
    CHECK(leases.size() == 1 && leases[0].logicalPath == "keep");
    manager.unloadAll();
}

TEST_SUITE_END

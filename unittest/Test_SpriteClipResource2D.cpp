#include <AY2D/SpriteClipResource2D.h>
#include <AY2DEditor/SpriteClipDocument2D.h>
#include <AY2DEditor/SpriteClipRouteResource2D.h>
#include <AYResource/ResourceManager.h>
#include <AYResource/ResourceRegistry.h>
#include <AYStorage/IPackageReader.h>
#include <AYStorage/IPackageWriter.h>
#include <AYTest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

namespace fs = std::filesystem;
using namespace ayt::ay2d;

namespace {
static constexpr unsigned char kPng[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D,
    0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x04,
    0x08, 0x06, 0x00, 0x00, 0x00, 0xA9, 0xF1, 0x9E, 0x7E, 0x00, 0x00, 0x00,
    0x4F, 0x49, 0x44, 0x41, 0x54, 0x78, 0x01, 0x01, 0x44, 0x00, 0xBB, 0xFF,
    0x00, 0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00,
    0xFF, 0xFF, 0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00,
    0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0x00, 0xFF,
    0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0xFF,
    0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF,
    0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0x3C, 0x40, 0x1F, 0xE1,
    0x52, 0xED, 0xFF, 0xA2, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44,
    0xAE, 0x42, 0x60, 0x82,
};

std::string document() {
    SpriteClipSet2D set;
    set.pages.push_back({"textures/actor-b.png", 32, 32});
    set.pages.push_back({"textures/actor-a.png", 32, 32});
    SpriteClipFrame2D frame;
    frame.page = 1;
    frame.width = frame.height = 16;
    frame.canvasWidth = frame.canvasHeight = 16;
    frame.pivotX = 8; frame.pivotY = 15;
    frame.cues = {"blink"};
    set.clips.push_back({"idle/south", true, {frame}});
    std::string bytes;
    if (!editor::encodeSpriteClipDocument2D(set, bytes)) return {};
    return bytes;
}

std::string pageDocument(std::string path, std::uint32_t width = 4) {
    SpriteClipSet2D set;
    set.pages.push_back({std::move(path), width, 4});
    SpriteClipFrame2D frame;
    frame.width = frame.height = 4;
    frame.canvasWidth = frame.canvasHeight = 4;
    frame.pivotX = 2; frame.pivotY = 3;
    set.clips.push_back({"idle", true, {frame}});
    std::string bytes;
    if (!editor::encodeSpriteClipDocument2D(set, bytes)) return {};
    return bytes;
}
} // namespace

TEST_SUITE(SpriteClipResource2DTests)

TEST_CASE(bound_route_resource_validates_bytes_and_clip_identity) {
    SpriteClipSet2D set;
    set.pages.push_back({"textures/actor.png", 4, 4});
    SpriteClipFrame2D frame;
    frame.width = frame.height = 4;
    frame.canvasWidth = frame.canvasHeight = 4;
    frame.durationMs = 100;
    set.clips.push_back({"idle", true, {frame}});
    std::string bytes;
    CHECK(editor::encodeBoundSpriteClipRouteDocument2D(
        {{"idle", SpriteFacing2D::Any, "idle", false}},
        set, "actors/hero.spc", bytes));
    SpriteClipRouteResource2D route;
    CHECK(route.loadFromBytes(bytes, "actors/hero.sproutes"));
    CHECK(route.clipDocument() == "actors/hero.spc");
    SpriteClipMap2D map;
    std::string error;
    CHECK(route.configureMap(set, "actors/hero.spc", map, &error));
    CHECK(map.size() == 1);
    CHECK_FALSE(route.configureMap(set, "actors/other.spc", map, &error));
    CHECK(map.size() == 1);
    CHECK_FALSE(route.loadFromBytes("{", "actors/hero.sproutes"));
    CHECK(route.clipDocument() == "actors/hero.spc");
    CHECK(registerSpriteClipRouteResource2D());
    CHECK(ayt::resource::ResourceRegistry::getTypeFromPath(
        "actors/hero.sproutes") == "SpriteClipRoutes2D");
    SpriteClipRouteResourceLoader2D loader;
    CHECK(loader.canLoad("actors/hero.sproutes"));
    CHECK_FALSE(loader.canLoad("actors/hero.json"));
    auto packed = std::dynamic_pointer_cast<SpriteClipRouteResource2D>(
        loader.loadFromBinary(bytes.data(), bytes.size()));
    CHECK(packed && packed->configureMap(set, "actors/hero.spc", map));
    CHECK(loader.loadFromBinary(nullptr, 1) == nullptr);
    CHECK(route.unload());
    CHECK_FALSE(route.configureMap(set, "actors/hero.spc", map));
}

TEST_CASE(loose_and_pak_bytes_preserve_validated_clips_and_page_identity) {
    const auto bytes = document();
    CHECK_FALSE(bytes.empty());
    if (bytes.empty()) return;
    SpriteClipResource2D resource;
    CHECK(resource.loadFromBytes(bytes, "actors/hero.spc"));
    CHECK(resource.clips().clips.size() == 1);
    CHECK(resource.clips().clips[0].frames[0].cues[0] == "blink");
    CHECK(resource.pagePaths().size() == 2);
    CHECK(resource.pagePaths()[0] == "textures/actor-a.png");
    CHECK(resource.pagePaths()[1] == "textures/actor-b.png");
    CHECK(resource.sizeInBytes() == bytes.size());
    CHECK_FALSE(resource.loadFromBytes("{", "actors/hero.spc"));
    CHECK_FALSE(resource.loadFromBytes(bytes, "actors/hero.txt"));
    CHECK(resource.clips().clips.size() == 1);

    SpriteClipPlayer2D player;
    CHECK(player.select(resource.clips(), "idle/south"));
    CHECK(player.frame() == &resource.clips().clips[0].frames[0]);
    player.clear();
    CHECK(resource.unload());
    CHECK(resource.clips().clips.empty());

    const auto unique = std::chrono::steady_clock::now()
        .time_since_epoch().count();
    const auto root = fs::temp_directory_path() /
        ("ay-sprite-clip-resource-" + std::to_string(unique));
    fs::create_directories(root);
    struct Cleanup {
        fs::path root;
        ~Cleanup() { std::error_code ignored; fs::remove_all(root, ignored); }
    } cleanup{root};
    const auto loosePath = root / "hero.spc";
    const auto pakPath = root / "actors.pak";
    {
        std::ofstream out(loosePath, std::ios::binary);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        CHECK(out.good());
    }
    CHECK(registerSpriteClipResource2D());
    CHECK(ayt::resource::ResourceRegistry::getTypeFromPath(
        loosePath.string()) == "SpriteClipDocument2D");
    auto loose = ayt::resource::ResourceManager::instance()
        .load<SpriteClipResource2D>(loosePath.string());
    CHECK(loose != nullptr);
    CHECK(loose && loose->clips().clips.size() == 1);
    ayt::resource::ResourceManager::instance().unloadResource(
        loosePath.string());

    auto writer = ayt::storage::IPackageWriter::create(pakPath.string());
    CHECK(writer != nullptr);
    if (!writer) return;
    CHECK(writer->addData(bytes.data(), bytes.size(), "actors/hero.spc"));
    CHECK(writer->flush());
    writer.reset();
    auto reader = ayt::storage::IPackageReader::open(pakPath.string());
    CHECK(reader != nullptr);
    if (!reader) return;
    const auto packed = reader->read("actors/hero.spc");
    SpriteClipResourceLoader2D loader;
    CHECK(loader.canLoad("actors/hero.spc"));
    CHECK_FALSE(loader.canLoad("actors/hero.txt"));
    auto fromPak = std::dynamic_pointer_cast<SpriteClipResource2D>(
        loader.loadFromBinary(packed.data(), packed.size()));
    CHECK(fromPak != nullptr);
    CHECK(fromPak && fromPak->clips().clips.size() == 1);
    CHECK(fromPak && fromPak->pagePaths().size() == 2);
    CHECK(loader.loadFromBinary(nullptr, 1) == nullptr);
    ayt::resource::ResourceManager::instance().unloadAll();
}

TEST_CASE(page_acquisition_is_complete_and_checks_decoded_dimensions) {
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = fs::temp_directory_path() /
        ("ay-sprite-pages-" + std::to_string(nonce));
    fs::create_directories(root / "textures");
    struct Cleanup {
        fs::path root;
        ~Cleanup() { std::error_code ignored; fs::remove_all(root, ignored); }
    } cleanup{root};
    {
        std::ofstream out(root / "textures/actor.png", std::ios::binary);
        out.write(reinterpret_cast<const char*>(kPng), sizeof(kPng));
        CHECK(out.good());
    }
    SpriteClipResource2D document;
    CHECK(document.loadFromBytes(pageDocument("textures/actor.png")));
    auto& manager = ayt::resource::ResourceManager::instance();
    std::vector<SpriteClipPageLease2D> pages;
    std::string error;
    CHECK(acquireSpriteClipPages2D(manager, document, root.string(), pages, error));
    CHECK(error.empty());
    CHECK(pages.size() == 1);
    CHECK(pages[0].logicalPath == "textures/actor.png");
    CHECK(pages[0].texture && pages[0].texture->getWidth() == 4);
    const auto original = pages[0].texture;

    SpriteClipResource2D wrongSize;
    CHECK(wrongSize.loadFromBytes(pageDocument("textures/actor.png", 5)));
    CHECK_FALSE(acquireSpriteClipPages2D(manager, wrongSize, root.string(), pages, error));
    CHECK_FALSE(error.empty());
    CHECK(pages.size() == 1 && pages[0].texture == original);

    SpriteClipResource2D missing;
    CHECK(missing.loadFromBytes(pageDocument("textures/missing.png")));
    CHECK_FALSE(acquireSpriteClipPages2D(manager, missing, root.string(), pages, error));
    CHECK(pages.size() == 1 && pages[0].texture == original);
    CHECK_FALSE(acquireSpriteClipPages2D(manager, document, "", pages, error));
    CHECK(pages.size() == 1 && pages[0].texture == original);
    pages.clear();
    manager.unloadAll();
}

TEST_CASE(loose_authoring_stage_replaces_only_complete_decoded_bundle) {
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = fs::temp_directory_path() /
        ("ay-sprite-stage-" + std::to_string(nonce));
    fs::create_directories(root / "textures");
    struct Cleanup {
        fs::path root;
        ~Cleanup() { std::error_code ignored; fs::remove_all(root, ignored); }
    } cleanup{root};
    const auto manifest = root / "hero.spc";
    const auto image = root / "textures/actor.png";
    const auto writeDocument = [&](std::uint32_t width) {
        std::ofstream out(manifest, std::ios::binary | std::ios::trunc);
        const auto bytes = pageDocument("textures/actor.png", width);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        return out.good();
    };
    const auto writeImage = [&](const unsigned char* bytes, std::size_t size) {
        std::ofstream out(image, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes),
                  static_cast<std::streamsize>(size));
        return out.good();
    };
    CHECK(writeDocument(4));
    CHECK(writeImage(kPng, sizeof(kPng)));
    std::shared_ptr<SpriteClipResource2D> loaded;
    std::vector<SpriteClipPageLease2D> pages;
    std::string error;
    CHECK(stageLooseSpriteClipBundle2D(root.string(), "hero.spc",
                                      loaded, pages, error));
    CHECK(error.empty());
    CHECK(loaded && loaded->clips().find("idle"));
    CHECK(pages.size() == 1);
    CHECK(pages[0].texture && pages[0].texture->getMipmapSize(0) == 64);
    const auto original = loaded;
    const auto originalTexture = pages[0].texture;

    CHECK(writeDocument(5));
    CHECK_FALSE(stageLooseSpriteClipBundle2D(root.string(), "hero.spc",
                                            loaded, pages, error));
    CHECK(loaded == original && pages[0].texture == originalTexture);
    CHECK(writeDocument(4));
    static constexpr unsigned char corrupt[]{137, 80, 78, 71, 13, 10, 26, 10};
    CHECK(writeImage(corrupt, sizeof(corrupt)));
    CHECK_FALSE(stageLooseSpriteClipBundle2D(root.string(), "hero.spc",
                                            loaded, pages, error));
    CHECK(loaded == original && pages[0].texture == originalTexture);
    CHECK(writeImage(kPng, sizeof(kPng)));
    CHECK_FALSE(stageLooseSpriteClipBundle2D(root.string(), "../hero.spc",
                                            loaded, pages, error));
    CHECK(loaded == original && pages[0].texture == originalTexture);
    CHECK(stageLooseSpriteClipBundle2D(root.string(), "hero.spc",
                                      loaded, pages, error));
    CHECK(loaded != original && pages[0].texture != originalTexture);
}

TEST_SUITE_END

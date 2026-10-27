#include <AY2D/SpriteClipResource2D.h>
#include <AY2DEditor/SpriteClipDocument2D.h>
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
} // namespace

TEST_SUITE(SpriteClipResource2DTests)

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

TEST_SUITE_END

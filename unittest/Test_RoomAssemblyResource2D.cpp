#include <AY2DEditor/RoomAssemblyDocument2D.h>
#include <AY2DEditor/RoomAssemblyCook2D.h>
#include <AY2DEditor/RoomAssemblyResource2D.h>
#include <AYAssetFormat/AssetFormat.h>
#include <AYResource/ResourceManager.h>
#include <AYResource/ResourceRegistry.h>
#include <AYTest.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

using namespace ayt::ay2d;
using namespace ayt::ay2d::editor;

TEST_SUITE(RoomAssemblyResource2DTests)

TEST_CASE(RegisteredRoomRecipeLoadsThroughResourceManagerAndBinaryAdapter) {
    const auto sample = (std::filesystem::path(__FILE__).parent_path()
        .parent_path() / "demo" / "RoomWalk.ayrooms.json").string();
    CHECK(ayt::asset_format::matchesPath(
        sample, ayt::asset_format::Id::RoomAssembly2D));
    CHECK(registerRoomAssemblyResource2D());
    CHECK(ayt::resource::ResourceRegistry::getTypeFromPath(sample)
        == "RoomAssembly2D");
    auto loaded = ayt::resource::ResourceManager::instance()
        .load<RoomAssemblyResource2D>(sample);
    CHECK(loaded != nullptr);
    CHECK(loaded->isLoaded());
    CHECK(loaded->config().worldId == "room-walk");
    CHECK(loaded->config().seed == 12345u);
    CHECK(loaded->sizeInBytes() > 0);

    std::string bytes, error;
    CHECK(saveRoomAssemblyDocument2D(loaded->config(), bytes, error));
    RoomAssemblyResourceLoader2D loader;
    CHECK(loader.canLoad(sample));
    CHECK(!loader.canLoad("room.json"));
    auto binary = std::dynamic_pointer_cast<RoomAssemblyResource2D>(
        loader.loadFromBinary(bytes.data(), bytes.size()));
    CHECK(binary != nullptr);
    CHECK(binary->config().worldId == loaded->config().worldId);
    CHECK(loader.loadFromBinary("{", 1) == nullptr);
    CHECK(loader.loadFromBinary(nullptr, 1) == nullptr);
    std::vector<std::uint8_t> cooked;
    CHECK(encodeRoomAssemblyCooked2D(loaded->config(), cooked, error));
    auto runtime = std::dynamic_pointer_cast<RoomAssemblyResource2D>(
        loader.loadFromBinary(cooked.data(), cooked.size()));
    CHECK(runtime != nullptr);
    CHECK(runtime->config().worldId == loaded->config().worldId);
    CHECK(loader.canLoad("room.rmb"));

    CHECK(!loaded->loadFromBytes("{"));
    CHECK(loaded->config().worldId == "room-walk");
    CHECK(loaded->unload());
    CHECK(!loaded->isLoaded());
    CHECK(loaded->sizeInBytes() == 0);
}

TEST_SUITE_END

#include <AY2DEditor/RoomAssemblyCook2D.h>
#include <AYTest.h>

#include <cstdint>
#include <string>
#include <vector>

using namespace ayt::ay2d;
using namespace ayt::ay2d::editor;

namespace {
RoomAssemblyConfig2D recipe() {
    RoomTemplate2D room;
    room.id = "plain";
    room.width = room.height = 7;
    room.northCol = room.eastRow = room.southCol = room.westRow = 3;
    room.cells.assign(49, 1);
    for (std::uint32_t y = 1; y < 6; ++y)
        for (std::uint32_t x = 1; x < 6; ++x)
            room.cells[y * 7 + x] = 0;
    room.startCell = TileCoord{2, 2};
    room.rewardCell = TileCoord{4, 2};
    room.exitCell = TileCoord{4, 4};
    room.markers = {{"supply", "object/cache", {2, 3},
        {{"prefab", "chest/oak"}}}};
    RoomAssemblyConfig2D config;
    config.worldId = "cook-test";
    config.seed = 987654321;
    config.roomColumns = config.roomRows = 2;
    config.templates = {room};
    config.fixedTemplates[0] = "plain";
    config.fixedTemplates[3] = "plain";
    config.portalLinks = {{"return", 0, 3, "supply", "supply", true, 3}};
    config.blockedConnections = {{0, 1}};
    config.requiredConnections = {{1, 3}};
    config.startRoom = 1;
    config.exitRoom = 2;
    return config;
}
} // namespace

TEST_SUITE(RoomAssemblyCook2DTests)

TEST_CASE(CookedRecipeRoundTripsAndRejectsDamagedEnvelope) {
    const auto config = recipe();
    std::vector<std::uint8_t> bytes;
    std::string error;
    CHECK(encodeRoomAssemblyCooked2D(config, bytes, error));
    CHECK(bytes.size() > kRoomAssemblyCooked2DHeaderBytes);
    CHECK(bytes[0] == 'A' && bytes[1] == 'Y'
        && bytes[2] == 'R' && bytes[3] == 'M');
    RoomAssemblyConfig2D loaded;
    CHECK(decodeRoomAssemblyCooked2D(bytes, loaded, error));
    CHECK(loaded.worldId == config.worldId);
    CHECK(loaded.seed == config.seed);
    CHECK(loaded.blockedConnections == config.blockedConnections);
    CHECK(loaded.requiredConnections == config.requiredConnections);
    CHECK(loaded.startRoom == config.startRoom);
    CHECK_INT_EQ(1u, loaded.portalLinks.size());
    CHECK(loaded.portalLinks[0].id == "return");
    CHECK(loaded.portalLinks[0].clockwiseQuarterTurns == 3);
    CHECK(loaded.exitRoom == config.exitRoom);
    CHECK(loaded.templates[0].startCell->x == 2);
    CHECK(loaded.templates[0].rewardCell->x == 4);
    CHECK(loaded.templates[0].exitCell->y == 4);
    CHECK(loaded.templates[0].markers[0].properties
        == config.templates[0].markers[0].properties);
    CHECK(assembleRoomLevel2D(loaded).generationId
        == assembleRoomLevel2D(config).generationId);

    loaded.worldId = "keep";
    auto damaged = bytes;
    damaged.back() ^= 1;
    CHECK(!decodeRoomAssemblyCooked2D(damaged, loaded, error));
    CHECK(loaded.worldId == "keep");
    damaged = bytes;
    damaged.push_back(0);
    CHECK(!decodeRoomAssemblyCooked2D(damaged, loaded, error));
    CHECK(loaded.worldId == "keep");
    damaged = bytes;
    damaged[4] = 2;
    CHECK(!decodeRoomAssemblyCooked2D(damaged, loaded, error));
    damaged = bytes;
    damaged[0] = 'X';
    CHECK(!decodeRoomAssemblyCooked2D(damaged, loaded, error));
    damaged = bytes;
    damaged.resize(kRoomAssemblyCooked2DHeaderBytes - 1);
    CHECK(!decodeRoomAssemblyCooked2D(damaged, loaded, error));

    auto invalid = config;
    invalid.templates[0].cells[0] = 0;
    std::vector<std::uint8_t> unchanged{7, 8, 9};
    CHECK(!encodeRoomAssemblyCooked2D(invalid, unchanged, error));
    CHECK_INT_EQ(3u, unchanged.size());
    CHECK_INT_EQ(7u, unchanged.front());
}

TEST_SUITE_END

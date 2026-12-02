#include <AY2DEditor/RoomAssemblyDocument2D.h>
#include <AYTest.h>

#include <cstdint>
#include <limits>
#include <string>

using namespace ayt::ay2d;
using namespace ayt::ay2d::editor;

namespace {

RoomTemplate2D plainRoom(const char* id) {
    RoomTemplate2D room;
    room.id = id;
    room.width = room.height = 7;
    room.northCol = room.southCol = room.eastRow = room.westRow = 3;
    room.cells.assign(49, 1);
    for (std::uint32_t y = 1; y < 6; ++y)
        for (std::uint32_t x = 1; x < 6; ++x)
            room.cells[y * 7 + x] = 0;
    return room;
}

RoomAssemblyConfig2D recipe() {
    RoomAssemblyConfig2D result;
    result.worldId = "authored-rooms";
    result.seed = std::numeric_limits<std::uint64_t>::max();
    result.roomColumns = result.roomRows = 2;
    result.templates = {plainRoom("plain"), plainRoom("cache")};
    result.templates[0].selectionWeight = 3;
    result.templates[1].selectionWeight = 1;
    result.templates[1].markers = {{"supply", "object/cache", {2, 2}}};
    result.templates[1].markers[0].properties = {
        {"prefab", "chest/oak"}, {"lootTable", "forest"}};
    result.templates[0].markers = {{"bridge", "portal", {3, 2}}};
    result.templates[0].startCell = TileCoord{2, 2};
    result.templates[0].rewardCell = TileCoord{4, 2};
    result.templates[0].exitCell = TileCoord{4, 4};
    result.fixedTemplates[0] = "cache";
    result.fixedTemplates[3] = "plain";
    result.portalLinks = {{"shortcut", 0, 3, "supply", "bridge", false, 2}};
    result.blockedConnections = {{0, 1}};
    result.requiredConnections = {{1, 3}};
    result.startRoom = 1;
    result.exitRoom = 2;
    return result;
}

bool replaceOnce(std::string& text, const std::string& from,
                 const std::string& to) {
    const auto pos = text.find(from);
    if (pos == std::string::npos) return false;
    text.replace(pos, from.size(), to);
    return true;
}

} // namespace

TEST_SUITE(RoomAssemblyDocument2DTests)

TEST_CASE(RoomRecipeJsonRoundTripsAllAuthoredContentAndGenerationIdentity) {
    const auto original = recipe();
    CHECK(validateRoomAssemblyConfig2D(original));
    std::string json, error;
    CHECK(saveRoomAssemblyDocument2D(original, json, error));
    CHECK(error.empty());
    CHECK(json.find("\"seed\": \"18446744073709551615\"") != std::string::npos);
    CHECK(json.find("\"#.....#\"") != std::string::npos);
    RoomAssemblyConfig2D loaded;
    CHECK(loadRoomAssemblyDocument2D(json, loaded, error));
    CHECK(error.empty());
    CHECK(loaded.worldId == original.worldId);
    CHECK(loaded.seed == original.seed);
    CHECK(loaded.roomColumns == original.roomColumns);
    CHECK(loaded.roomRows == original.roomRows);
    CHECK_INT_EQ(original.templates.size(), loaded.templates.size());
    CHECK(loaded.templates[1].cells == original.templates[1].cells);
    CHECK_INT_EQ(1u, loaded.templates[1].markers.size());
    CHECK(loaded.templates[1].markers[0].kind == "object/cache");
    CHECK(loaded.templates[1].markers[0].properties
        == original.templates[1].markers[0].properties);
    CHECK(loaded.templates[0].startCell.has_value());
    CHECK(loaded.templates[0].startCell->x == 2);
    CHECK(loaded.templates[0].rewardCell->x == 4);
    CHECK(loaded.templates[0].exitCell->y == 4);
    CHECK(loaded.fixedTemplates == original.fixedTemplates);
    CHECK_INT_EQ(1u, loaded.portalLinks.size());
    CHECK(loaded.portalLinks[0].id == "shortcut");
    CHECK(!loaded.portalLinks[0].bidirectional);
    CHECK(loaded.portalLinks[0].clockwiseQuarterTurns == 2);
    CHECK(json.find("\"clockwiseQuarterTurns\": 2") != std::string::npos);
    CHECK(loaded.blockedConnections == original.blockedConnections);
    CHECK(loaded.requiredConnections == original.requiredConnections);
    CHECK(loaded.startRoom == original.startRoom);
    CHECK(loaded.exitRoom == original.exitRoom);
    const auto before = assembleRoomLevel2D(original);
    const auto after = assembleRoomLevel2D(loaded);
    CHECK(!before.usedFallback);
    CHECK(!after.usedFallback);
    CHECK(before.generationId == after.generationId);
    CHECK(before.markers.size() == after.markers.size());
    CHECK_INT_EQ(1u, before.portalLinks.size());
    CHECK(before.portalLinks[0].persistentId
        == after.portalLinks[0].persistentId);
    CHECK(before.portalLinks[0].clockwiseQuarterTurns == 2);
    CHECK(before.markers[0].properties == after.markers[0].properties);
}

TEST_CASE(RoomMarkerStateJsonRoundTripsOnlyCurrentGenerationTombstones) {
    const auto config = recipe();
    const auto level = assembleRoomLevel2D(config);
    CHECK(!level.usedFallback);
    CHECK(!level.markers.empty());
    RoomMarkerState2D saved{level.generationId, {}};
    CHECK(removeRoomMarker2D(level, level.markers[0].persistentId, saved));
    std::string json, error;
    CHECK(saveRoomMarkerStateDocument2D(level, saved, json, error));
    RoomMarkerState2D loaded{"keep", {}};
    CHECK(loadRoomMarkerStateDocument2D(level, json, loaded, error));
    CHECK(loaded.generationId == saved.generationId);
    CHECK(loaded.removedMarkerIds == saved.removedMarkerIds);

    auto wrong = json;
    CHECK(replaceOnce(wrong, level.markers[0].persistentId, "unknown-marker"));
    CHECK(!loadRoomMarkerStateDocument2D(level, wrong, loaded, error));
    CHECK(loaded.removedMarkerIds == saved.removedMarkerIds);
    wrong = json;
    CHECK(replaceOnce(wrong, "\"schemaVersion\": 1", "\"schemaVersion\": 2"));
    CHECK(!loadRoomMarkerStateDocument2D(level, wrong, loaded, error));
    wrong = json;
    CHECK(replaceOnce(wrong, "\"removedMarkerIds\"", "\"unknown\""));
    CHECK(!loadRoomMarkerStateDocument2D(level, wrong, loaded, error));
    CHECK(loaded.generationId == saved.generationId);

    auto changed = config;
    changed.templates[1].markers[0].properties["prefab"] = "chest/iron";
    const auto newLevel = assembleRoomLevel2D(changed);
    CHECK(!saveRoomMarkerStateDocument2D(newLevel, saved, wrong, error));
    CHECK(!loadRoomMarkerStateDocument2D(newLevel, json, loaded, error));
}

TEST_CASE(RoomRecipeJsonRejectsInvalidOrUnknownContentWithoutPublishing) {
    const auto original = recipe();
    std::string json, error;
    CHECK(saveRoomAssemblyDocument2D(original, json, error));
    RoomAssemblyConfig2D loaded = original;
    loaded.worldId = "keep-this";
    const auto checkRejected = [&](std::string bad) {
        CHECK(!loadRoomAssemblyDocument2D(bad, loaded, error));
        CHECK(!error.empty());
        CHECK(loaded.worldId == "keep-this");
        CHECK(loaded.seed == original.seed);
    };
    auto bad = json;
    CHECK(replaceOnce(bad, "\"schemaVersion\": 1", "\"schemaVersion\": 2"));
    checkRejected(bad);
    bad = json;
    CHECK(replaceOnce(bad, "\"seed\": \"18446744073709551615\"",
                           "\"seed\": \"18446744073709551616\""));
    checkRejected(bad);
    bad = json;
    CHECK(replaceOnce(bad, "\"#.....#\"", "\"#..x..#\""));
    checkRejected(bad);
    bad = json;
    CHECK(replaceOnce(bad, "\"worldId\": \"authored-rooms\"",
                           "\"worldId\": \"authored-rooms\", \"typo\": 1"));
    checkRejected(bad);
    bad = json;
    CHECK(replaceOnce(bad, "\"room\": 0", "\"room\": 99"));
    checkRejected(bad);
    checkRejected(std::string(4 * 1024 * 1024 + 1, ' '));

    bad = json;
    CHECK(replaceOnce(bad, "\"schemaVersion\": 1",
                           "\"schemaVersion\": 2, \"schemaVersion\": 1"));
    checkRejected(bad);
    CHECK(error == "duplicate field: schemaVersion");
    bad = json;
    CHECK(replaceOnce(bad, R"("prefab": "chest/oak")",
                           R"("prefab": "chest/iron", "pre\u0066ab": "chest/oak")"));
    checkRejected(bad);
    CHECK(error == "duplicate field: prefab");

    auto invalid = original;
    invalid.templates[0].cells[0] = 0;
    std::string output = "unchanged";
    CHECK(!saveRoomAssemblyDocument2D(invalid, output, error));
    CHECK(output == "unchanged");
}

TEST_SUITE_END

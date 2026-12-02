#include <AY2D/RoomAssembly2D.h>
#include <AY2D/TilemapCollisionAdapter.h>
#include <AYTest.h>

#include <algorithm>
#include <array>
#include <limits>
#include <locale>

using namespace ayt::ay2d;

namespace {
RoomTemplate2D plainRoom(const char* id) {
    RoomTemplate2D room;
    room.id = id;
    room.width = room.height = 7;
    room.northCol = room.southCol = room.eastRow = room.westRow = 3;
    room.cells.assign(49, 1);
    for (std::uint32_t y = 1; y < 6; ++y)
        for (std::uint32_t x = 1; x < 6; ++x) room.cells[y * 7 + x] = 0;
    return room;
}

RoomAssemblyConfig2D config() {
    RoomAssemblyConfig2D result;
    result.worldId = "test-world";
    result.seed = 12345;
    result.roomColumns = result.roomRows = 2;
    result.templates = {plainRoom("plain"), plainRoom("cover")};
    result.templates[1].cells[1 * 7 + 1] = 1;
    return result;
}
}

TEST_SUITE(RoomAssembly2DTests)
TEST_CASE(AuthoredSeedPreflightRejectsInvalidContentAndReportsGeneratedIdentities) {
    const auto input = config();
    std::string error = "stale";
    CHECK(validateRoomAssemblyConfig2D(input, &error));
    CHECK(error.empty());
    const std::array<std::uint64_t, 3> seeds{3, 9, 15};
    const auto audit = auditRoomAssemblySeeds2D(input, seeds);
    CHECK(audit.valid);
    CHECK(audit.diagnostic.empty());
    CHECK_INT_EQ(seeds.size(), audit.seeds.size());
    for (std::size_t i = 0; i < seeds.size(); ++i) {
        auto withSeed = input;
        withSeed.seed = seeds[i];
        const auto level = assembleRoomLevel2D(withSeed);
        CHECK(audit.seeds[i].valid);
        CHECK(audit.seeds[i].seed == seeds[i]);
        CHECK(audit.seeds[i].generationId == level.generationId);
        CHECK(audit.seeds[i].diagnostic.empty());
        CHECK_INT_EQ(input.templates.size(), audit.seeds[i].templateCounts.size());
        CHECK_INT_EQ(level.rooms.size(), audit.seeds[i].templateCounts[0]
            + audit.seeds[i].templateCounts[1]);
    }
    CHECK(input.seed == 12345u);

    auto invalid = input;
    invalid.fixedTemplates[4] = "plain";
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid, &error));
    CHECK(!error.empty());
    const auto rejected = auditRoomAssemblySeeds2D(invalid, seeds);
    CHECK_FALSE(rejected.valid);
    CHECK(rejected.seeds.empty());
    CHECK(!rejected.diagnostic.empty());
    const std::array<std::uint64_t, 2> repeated{3, 3};
    CHECK_FALSE(auditRoomAssemblySeeds2D(input, repeated).valid);
    CHECK_FALSE(auditRoomAssemblySeeds2D(input, {}).valid);
    std::array<std::uint64_t, 257> excessive{};
    CHECK_FALSE(auditRoomAssemblySeeds2D(input, excessive).valid);
}

TEST_CASE(SeededLayoutRebuildsStableRoomsAndRewardGatePath) {
    const auto input = config();
    const auto first = assembleRoomLevel2D(input);
    const auto second = assembleRoomLevel2D(input);
    CHECK(!first.usedFallback);
    CHECK(validateRoomLevel2D(first));
    CHECK(first.cells == second.cells);
    CHECK(first.generationId == second.generationId);
    CHECK(first.rewardId == second.rewardId);
    CHECK_INT_EQ(4u, first.rooms.size());
    CHECK_INT_EQ(3u, first.connections.size());
    CHECK(first.startId != first.exitId);
}

TEST_CASE(SavedRoomIdentityIsIndependentOfNumericLocale) {
    class GroupedNumbers final : public std::numpunct<char> {
        char do_thousands_sep() const override { return '_'; }
        std::string do_grouping() const override { return "\3"; }
    };
    struct RestoreLocale {
        std::locale previous = std::locale();
        ~RestoreLocale() { std::locale::global(previous); }
    } restoreLocale;

    const auto input = config();
    std::locale::global(std::locale::classic());
    const auto saved = assembleRoomLevel2D(input);
    CHECK(!saved.usedFallback);

    std::locale::global(std::locale(std::locale::classic(), new GroupedNumbers));
    RoomLevel2D restored;
    CHECK(restoreRoomLevel2D(input, saved.generationId, restored));
    CHECK(restored.generationId == saved.generationId);
    CHECK(restored.rewardId == saved.rewardId);
    CHECK(restored.cells == saved.cells);
}

TEST_CASE(AuthorBlockedSeamsConstrainTreeAndLoopsWithoutBreakingGate) {
    const auto baseline = config();
    auto masked = baseline;
    masked.blockedConnections = {{0, 1}};
    masked.extraConnections = 32;
    CHECK(validateRoomAssemblyConfig2D(masked));
    const auto original = assembleRoomLevel2D(baseline);
    const auto level = assembleRoomLevel2D(masked);
    CHECK(!level.usedFallback);
    CHECK(validateRoomLevel2D(level));
    CHECK(level.generationId != original.generationId);
    for (const auto& edge : level.connections)
        CHECK(!((edge.first == 0 && edge.second == 1)
            || (edge.first == 1 && edge.second == 0)));
    CHECK_INT_EQ(3u, level.connections.size());
    CHECK(assembleRoomLevel2D(masked).generationId == level.generationId);

    auto invalid = masked;
    invalid.blockedConnections = {{0, 1}, {0, 2}};
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
    CHECK(assembleRoomLevel2D(invalid).usedFallback);
    invalid.blockedConnections = {{0, 2}, {0, 1}};
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
    invalid.blockedConnections = {{0, 3}};
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
    invalid.blockedConnections = {{1, 0}};
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
}

TEST_CASE(AuthoredRequiredSeamsStayOpenInSeededTreeAndPreserveGateCut) {
    const auto baseline = config();
    auto authored = baseline;
    authored.requiredConnections = {{0, 1}, {1, 3}};
    authored.extraConnections = 32;
    CHECK(validateRoomAssemblyConfig2D(authored));
    const auto first = assembleRoomLevel2D(authored);
    const auto second = assembleRoomLevel2D(authored);
    CHECK(!first.usedFallback);
    CHECK(validateRoomLevel2D(first));
    CHECK(first.generationId != assembleRoomLevel2D(baseline).generationId);
    CHECK(first.generationId == second.generationId);
    CHECK(first.cells == second.cells);
    for (const auto& [a, b] : authored.requiredConnections)
        CHECK(std::any_of(first.connections.begin(), first.connections.end(),
            [&](const RoomConnection2D& edge) {
                return (edge.first == a && edge.second == b)
                    || (edge.first == b && edge.second == a);
            }));
    const std::array<std::uint64_t, 4> seeds{1, 2, 3, 4};
    const auto audit = auditRoomAssemblySeeds2D(authored, seeds);
    CHECK(audit.valid);

    auto invalid = authored;
    invalid.blockedConnections = {{0, 1}};
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
    invalid = authored;
    invalid.requiredConnections = {{1, 3}, {0, 1}};
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
    invalid = authored;
    invalid.requiredConnections = {{0, 3}};
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
    invalid = authored;
    invalid.roomColumns = invalid.roomRows = 3;
    invalid.requiredConnections = {{0, 1}, {0, 3}, {1, 4}, {3, 4}};
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
}

TEST_CASE(MaximumAuthoredRequiredTreeKeepsEverySeamAndExitGateValid) {
    auto authored = config();
    authored.roomColumns = authored.roomRows = 16;
    for (std::uint32_t row = 0; row < 16; ++row) {
        for (std::uint32_t col = 0; col < 15; ++col) {
            const auto room = row * 16 + col;
            authored.requiredConnections.emplace_back(room, room + 1);
        }
        if (row < 15)
            authored.requiredConnections.emplace_back(row * 16,
                                                       (row + 1) * 16);
    }
    std::sort(authored.requiredConnections.begin(),
              authored.requiredConnections.end());
    CHECK_INT_EQ(255u, authored.requiredConnections.size());
    CHECK(validateRoomAssemblyConfig2D(authored));
    const auto level = assembleRoomLevel2D(authored);
    CHECK(!level.usedFallback);
    CHECK(validateRoomLevel2D(level));
    CHECK_INT_EQ(255u, level.connections.size());
}

TEST_CASE(AuthoredRoleAnchorsPlaceStartRewardAndExitOnReachableCells) {
    const auto baseline = config();
    auto authored = baseline;
    for (auto& room : authored.templates) {
        room.startCell = TileCoord{2, 2};
        room.rewardCell = TileCoord{4, 2};
        room.exitCell = TileCoord{4, 4};
    }
    CHECK(validateRoomAssemblyConfig2D(authored));
    const auto level = assembleRoomLevel2D(authored);
    CHECK(!level.usedFallback);
    CHECK(validateRoomLevel2D(level));
    CHECK(level.start.x == 2 && level.start.y == 2);
    CHECK(level.exit.x == 10 && level.exit.y == 10);
    CHECK(level.reward.x % 6 == 4 && level.reward.y % 6 == 2);
    CHECK(level.generationId != assembleRoomLevel2D(baseline).generationId);

    auto invalid = authored;
    invalid.templates[1].startCell = TileCoord{1, 1}; // A wall in cover.
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
    invalid = authored;
    invalid.templates[0].markers = {{"anchor", "object/cache", {2, 2}}};
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
    invalid = authored;
    invalid.templates[0].exitCell = TileCoord{-1, 2};
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
}

TEST_CASE(AuthoredStartAndExitSlotsShapeTheRewardGateRoute) {
    auto authored = config();
    authored.roomColumns = 3;
    authored.roomRows = 2;
    authored.startRoom = 2;
    authored.exitRoom = 3;
    authored.requiredConnections = {{0, 1}, {0, 3}, {1, 2}};
    authored.extraConnections = 32;
    CHECK(validateRoomAssemblyConfig2D(authored));
    const auto level = assembleRoomLevel2D(authored);
    CHECK(!level.usedFallback);
    CHECK(validateRoomLevel2D(level));
    CHECK(level.start.x == 15 && level.start.y == 3);
    CHECK(level.exit.x == 3 && level.exit.y == 9);
    CHECK(level.reward.x == 3 && level.reward.y == 3);
    CHECK(assembleRoomLevel2D(authored).generationId == level.generationId);
    auto defaults = authored;
    defaults.startRoom.reset();
    defaults.exitRoom.reset();
    CHECK(level.generationId != assembleRoomLevel2D(defaults).generationId);
    auto explicitDefaults = defaults;
    explicitDefaults.startRoom = 0;
    explicitDefaults.exitRoom = 5;
    CHECK(assembleRoomLevel2D(defaults).generationId
        == assembleRoomLevel2D(explicitDefaults).generationId);

    auto invalid = authored;
    invalid.exitRoom = 1;
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
    invalid = authored;
    invalid.startRoom = 6;
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
    invalid = authored;
    invalid.exitRoom = 2;
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
}

TEST_CASE(MaximumRoomGridKeepsTopologyIdentityAndMarkerPlansValid) {
    auto input = config();
    input.roomColumns = input.roomRows = 16;
    input.seed = 8675309;
    input.templates[0].minInstances = 96;
    input.templates[0].maxInstances = 160;
    input.templates[1].minInstances = 96;
    input.templates[1].maxInstances = 160;
    input.templates[0].markers = {{"point", "object/cache", {2, 2}}};
    input.templates[1].markers = {{"point", "object/cache", {2, 2}}};
    CHECK(validateRoomAssemblyConfig2D(input));
    const auto level = assembleRoomLevel2D(input);
    CHECK_FALSE(level.usedFallback);
    CHECK(validateRoomLevel2D(level));
    CHECK_INT_EQ(256u, level.rooms.size());
    CHECK_INT_EQ(256u, level.markers.size());
    CHECK_INT_EQ(97u, level.width);
    CHECK_INT_EQ(97u, level.height);
    CHECK(assembleRoomLevel2D(input).generationId == level.generationId);
    RoomLevel2D restored;
    CHECK(restoreRoomLevel2D(input, level.generationId, restored));
    RoomMarkerState2D state{level.generationId, {}};
    const std::array<std::uint32_t, 2> active{0, 255};
    RoomMarkerActivationPlan2D plan;
    CHECK(planRoomMarkerActivation2D(restored, state, active, {}, plan));
    CHECK_INT_EQ(2u, plan.create.size());
    auto invalid = input;
    invalid.roomColumns = 17;
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
    invalid = input;
    invalid.templates[0].minInstances = 257;
    CHECK_FALSE(validateRoomAssemblyConfig2D(invalid));
    auto wide = input;
    RoomTemplate2D large;
    large.id = "large";
    large.width = large.height = 15;
    large.northCol = large.eastRow = large.southCol = large.westRow = 7;
    large.cells.assign(225, 1);
    for (std::uint32_t y = 1; y < 14; ++y)
        for (std::uint32_t x = 1; x < 14; ++x)
            large.cells[y * 15 + x] = 0;
    large.minInstances = 256;
    large.maxInstances = 256;
    wide.templates = {large};
    CHECK(validateRoomAssemblyConfig2D(wide));
    const auto maximumCells = assembleRoomLevel2D(wide);
    CHECK_FALSE(maximumCells.usedFallback);
    CHECK(validateRoomLevel2D(maximumCells));
    CHECK_INT_EQ(225u, maximumCells.width);
    CHECK_INT_EQ(225u, maximumCells.height);
}

TEST_CASE(OptionalRoomLoopsKeepTheExitGateMandatory) {
    auto input = config();
    input.roomColumns = input.roomRows = 3;
    const auto tree = assembleRoomLevel2D(input);
    CHECK(validateRoomLevel2D(tree));
    input.extraConnections = 3;
    const auto looped = assembleRoomLevel2D(input);
    const auto repeated = assembleRoomLevel2D(input);
    CHECK(!looped.usedFallback);
    CHECK(validateRoomLevel2D(looped));
    CHECK(looped.connections.size() > tree.connections.size());
    CHECK(looped.generationId != tree.generationId);
    CHECK(looped.cells == repeated.cells);
    CHECK(looped.connections.size() == repeated.connections.size());
    CHECK(looped.gate.x == tree.gate.x && looped.gate.y == tree.gate.y);
    RoomLevel2D restored;
    CHECK(restoreRoomLevel2D(input, looped.generationId, restored));
    CHECK(restored.cells == looped.cells);
    CHECK(!restoreRoomLevel2D(input, tree.generationId, restored));
    const std::array<std::uint64_t, 8> seeds{1, 2, 3, 5, 8, 13, 21, 34};
    const auto audit = auditRoomAssemblySeeds2D(input, seeds);
    CHECK(audit.valid);
    CHECK_INT_EQ(seeds.size(), audit.seeds.size());

    auto duplicate = looped;
    duplicate.connections.push_back(looped.connections.front());
    CHECK(!validateRoomLevel2D(duplicate));
    auto bypass = looped;
    const std::uint32_t exit = 8;
    const auto other = std::any_of(looped.connections.begin(),
        looped.connections.end(), [&](const RoomConnection2D& edge) {
            return (edge.first == 7 && edge.second == exit)
                || (edge.second == 7 && edge.first == exit);
        }) ? 5u : 7u;
    const TileCoord door = other == 7
        ? TileCoord{looped.rooms[7].origin.x + 6,
                    looped.rooms[7].origin.y + 3}
        : TileCoord{looped.rooms[5].origin.x + 3,
                    looped.rooms[5].origin.y + 6};
    bypass.connections.push_back({other, exit, door});
    bypass.cells[static_cast<std::size_t>(door.y) * bypass.width + door.x] = 0;
    CHECK(!validateRoomLevel2D(bypass));

    input.extraConnections = 33;
    CHECK(!validateRoomAssemblyConfig2D(input));
}

TEST_CASE(AuthoredContentMarkersHaveStableReachableRoomIdentities) {
    auto input = config();
    input.templates[0].markers = {{"patrol-a", "actor/patrol", {2, 2}}};
    input.templates[0].markers[0].properties = {{"prefab", "npc/patrol"}};
    input.templates[1].markers = {{"chest-a", "object/container", {2, 2}}};
    const auto first = assembleRoomLevel2D(input);
    const auto second = assembleRoomLevel2D(input);
    CHECK(!first.usedFallback);
    CHECK(validateRoomLevel2D(first));
    CHECK_INT_EQ(first.rooms.size(), first.markers.size());
    CHECK_INT_EQ(first.markers.size(), second.markers.size());
    for (std::size_t i = 0; i < first.markers.size(); ++i) {
        const auto& marker = first.markers[i];
        CHECK(marker.room == i);
        CHECK(marker.persistentId == second.markers[i].persistentId);
        CHECK(marker.persistentId.starts_with(first.rooms[i].persistentId + "/marker/"));
        CHECK(first.cells[static_cast<std::size_t>(marker.cell.y) * first.width
            + static_cast<std::size_t>(marker.cell.x)] == 0);
    }
    RoomLevel2D restored;
    CHECK(restoreRoomLevel2D(input, first.generationId, restored));
    CHECK(restored.markers[0].persistentId == first.markers[0].persistentId);
    CHECK(restored.markers[0].properties == first.markers[0].properties);
    auto changed = input;
    changed.templates[0].markers[0].kind = "actor/guard";
    CHECK(assembleRoomLevel2D(changed).generationId != first.generationId);
    CHECK(!restoreRoomLevel2D(changed, first.generationId, restored));
    changed = input;
    changed.templates[0].markers[0].properties["prefab"] = "npc/guard";
    CHECK(assembleRoomLevel2D(changed).generationId != first.generationId);
    CHECK(!restoreRoomLevel2D(changed, first.generationId, restored));
    changed = input;
    changed.templates[0].markers[0].properties["bad key"] = "x";
    CHECK(!validateRoomAssemblyConfig2D(changed));
    changed = input;
    changed.templates[0].markers[0].properties["prefab"] = std::string(257, 'x');
    CHECK(!validateRoomAssemblyConfig2D(changed));
    auto forged = first;
    forged.markers[0].cell = first.gate;
    CHECK(!validateRoomLevel2D(forged));
    forged = first;
    forged.markers[0].persistentId = first.markers[1].persistentId;
    CHECK(!validateRoomLevel2D(forged));
}

TEST_CASE(PinnedRoomPortalsExposeLogicalEndpointsAndGateRequirement) {
    auto input = config();
    input.templates[0].markers = {{"entry", "portal", {2, 2}},
                                  {"mirror", "portal", {4, 2}}};
    input.templates[1].markers = {{"exit", "portal", {2, 2}}};
    input.fixedTemplates[0] = "plain";
    input.fixedTemplates[3] = "cover";
    input.portalLinks = {{"loop-a", 0, 3, "entry", "exit", true},
                         {"self", 0, 0, "entry", "mirror", false}};
    CHECK(validateRoomAssemblyConfig2D(input));
    const auto level = assembleRoomLevel2D(input);
    CHECK(!level.usedFallback);
    CHECK(validateRoomLevel2D(level));
    CHECK_INT_EQ(2u, level.portalLinks.size());
    const auto& link = level.portalLinks[0];
    CHECK(link.persistentId == level.generationId + "/portal/loop-a");
    CHECK(link.fromMarkerId == level.rooms[0].persistentId + "/marker/entry");
    CHECK(link.toMarkerId == level.rooms[3].persistentId + "/marker/exit");
    CHECK(link.fromRoom == 0 && link.toRoom == 3);
    CHECK(link.bidirectional);
    CHECK(link.requiresGateOpen);
    CHECK(!level.portalLinks[1].bidirectional);
    CHECK(!level.portalLinks[1].requiresGateOpen);
    RoomPortalTransition2D transition;
    transition.portalId = "keep";
    CHECK(!resolveRoomPortal2D(level, link.persistentId,
        link.fromMarkerId, false, transition));
    CHECK(transition.portalId == "keep");
    CHECK(resolveRoomPortal2D(level, link.persistentId,
        link.fromMarkerId, true, transition));
    CHECK(transition.destinationMarkerId == link.toMarkerId);
    CHECK(transition.destinationRoom == 3);
    CHECK(transition.destinationCell.x == link.toCell.x);
    CHECK(resolveRoomPortal2D(level, link.persistentId,
        link.toMarkerId, true, transition));
    CHECK(transition.destinationRoom == 0);
    CHECK(resolveRoomPortal2D(level, level.portalLinks[1].persistentId,
        level.portalLinks[1].fromMarkerId, false, transition));
    CHECK(!resolveRoomPortal2D(level, level.portalLinks[1].persistentId,
        level.portalLinks[1].toMarkerId, false, transition));
    CHECK(!resolveRoomPortal2D(level, "unknown",
        link.fromMarkerId, true, transition));
    RoomMarkerState2D markerState{level.generationId, {}};
    std::vector<RoomPortalTransition2D> outgoing;
    CHECK(listActiveRoomPortals2D(level, markerState, 0, false, outgoing));
    CHECK_INT_EQ(1u, outgoing.size());
    CHECK(outgoing[0].portalId == level.portalLinks[1].persistentId);
    CHECK(listActiveRoomPortals2D(level, markerState, 0, true, outgoing));
    CHECK_INT_EQ(2u, outgoing.size());
    CHECK(outgoing[0].portalId == link.persistentId);
    CHECK(listActiveRoomPortals2D(level, markerState, 3, true, outgoing));
    CHECK_INT_EQ(1u, outgoing.size());
    CHECK(outgoing[0].destinationRoom == 0);
    CHECK(!listActiveRoomPortals2D(level, markerState, 4, true, outgoing));
    CHECK_INT_EQ(1u, outgoing.size());
    CHECK(resolveActiveRoomPortal2D(level, markerState, link.persistentId,
        link.fromMarkerId, true, transition));
    CHECK(removeRoomMarker2D(level, link.toMarkerId, markerState));
    transition.portalId = "keep";
    CHECK(!resolveActiveRoomPortal2D(level, markerState, link.persistentId,
        link.fromMarkerId, true, transition));
    CHECK(transition.portalId == "keep");
    CHECK(listActiveRoomPortals2D(level, markerState, 0, true, outgoing));
    CHECK_INT_EQ(1u, outgoing.size());
    markerState.generationId = "stale";
    CHECK(!resolveActiveRoomPortal2D(level, markerState, link.persistentId,
        link.fromMarkerId, true, transition));
    auto forged = level;
    forged.portalLinks[0].requiresGateOpen = false;
    CHECK(!validateRoomLevel2D(forged));
    forged = level;
    forged.portalLinks[0].toCell.x++;
    CHECK(!validateRoomLevel2D(forged));
    auto invalid = input;
    invalid.fixedTemplates.erase(3);
    CHECK(!validateRoomAssemblyConfig2D(invalid));
    invalid = input;
    invalid.portalLinks[0].toMarker = "missing";
    CHECK(!validateRoomAssemblyConfig2D(invalid));
    invalid = input;
    invalid.portalLinks[0].clockwiseQuarterTurns = 4;
    CHECK(!validateRoomAssemblyConfig2D(invalid));
    invalid = input;
    invalid.portalLinks.push_back(invalid.portalLinks[0]);
    CHECK(!validateRoomAssemblyConfig2D(invalid));
}

TEST_CASE(RoomPortalTransformKeepsOffsetAndDirectionAcrossBothEndpoints) {
    auto input = config();
    input.templates[0].markers = {{"entry", "portal", {2, 2}}};
    input.templates[1].markers = {{"exit", "portal", {2, 2}}};
    input.fixedTemplates[0] = "plain";
    input.fixedTemplates[3] = "cover";
    input.portalLinks = {{"link", 0, 3, "entry", "exit", true, 1}};
    const auto level = assembleRoomLevel2D(input);
    CHECK_FALSE(level.usedFallback);
    const auto& link = level.portalLinks.front();
    RoomMarkerState2D state{level.generationId, {}};
    RoomPortalTransition2D forward;
    CHECK(resolveActiveRoomPortal2D(level, state, link.persistentId,
        link.fromMarkerId, true, forward));
    CHECK(forward.clockwiseQuarterTurns == 1);
    RoomPortalTransform2D transform;
    CHECK(makeRoomPortalTransform2D(forward, 2.0f, 3.0f, transform));
    const RoomPortalPoint2D source{
        (forward.sourceCell.x + 0.5f) * 2.0f + 0.25f,
        (forward.sourceCell.y + 0.5f) * 3.0f};
    RoomPortalPoint2D destination;
    CHECK(mapRoomPortalPoint2D(transform, source, destination));
    CHECK(destination.x == (forward.destinationCell.x + 0.5f) * 2.0f);
    CHECK(destination.y == (forward.destinationCell.y + 0.5f) * 3.0f + 0.25f);
    RoomPortalPoint2D velocity;
    CHECK(mapRoomPortalVector2D(transform, {2.0f, 0.0f}, velocity));
    CHECK(velocity.x == 0.0f && velocity.y == 2.0f);

    RoomPortalTransition2D reverse;
    CHECK(resolveActiveRoomPortal2D(level, state, link.persistentId,
        link.toMarkerId, true, reverse));
    CHECK(reverse.clockwiseQuarterTurns == 3);
    RoomPortalTransform2D inverse;
    CHECK(makeRoomPortalTransform2D(reverse, 2.0f, 3.0f, inverse));
    RoomPortalPoint2D restored;
    CHECK(mapRoomPortalPoint2D(inverse, destination, restored));
    CHECK(restored.x == source.x && restored.y == source.y);
    CHECK(mapRoomPortalVector2D(inverse, velocity, restored));
    CHECK(restored.x == 2.0f && restored.y == 0.0f);
    transform.tx = 42.0f;
    CHECK(!makeRoomPortalTransform2D(forward, 0.0f, 3.0f, transform));
    forward.clockwiseQuarterTurns = 4;
    CHECK(!makeRoomPortalTransform2D(forward, 2.0f, 3.0f, transform));
    CHECK(transform.tx == 42.0f);
    restored = {7.0f, 8.0f};
    CHECK(!mapRoomPortalPoint2D(transform,
        {std::numeric_limits<float>::infinity(), 0.0f}, restored));
    CHECK(restored.x == 7.0f && restored.y == 8.0f);
}

TEST_CASE(RoomPortalViewRangeFiltersOnlySourceAnchors) {
    auto input = config();
    input.templates[0].markers = {{"entry", "portal", {2, 2}},
                                  {"mirror", "portal", {4, 2}}};
    input.templates[1].markers = {{"exit", "portal", {2, 2}}};
    input.fixedTemplates[0] = "plain";
    input.fixedTemplates[3] = "cover";
    input.portalLinks = {{"across", 0, 3, "entry", "exit", true},
                         {"mirror", 0, 0, "mirror", "entry", false}};
    const auto level = assembleRoomLevel2D(input);
    CHECK_FALSE(level.usedFallback);
    RoomMarkerState2D state{level.generationId, {}};
    const auto& nearAnchor = level.portalLinks[0].fromCell;
    const RoomPortalPoint2D observer{nearAnchor.x + 0.5f,
                                      nearAnchor.y + 0.5f};
    std::vector<RoomPortalTransition2D> views;
    CHECK(listNearbyRoomPortals2D(level, state, 0, true, observer,
        1.0f, 1.0f, 0.0f, views));
    CHECK_INT_EQ(1u, views.size());
    CHECK(views[0].portalId == level.portalLinks[0].persistentId);
    CHECK(listNearbyRoomPortals2D(level, state, 0, true, observer,
        1.0f, 1.0f, 2.0f, views));
    CHECK_INT_EQ(2u, views.size());
    CHECK(listNearbyRoomPortals2D(level, state, 0, false, observer,
        1.0f, 1.0f, 2.0f, views));
    CHECK_INT_EQ(1u, views.size());
    CHECK(views[0].portalId == level.portalLinks[1].persistentId);
    CHECK(!listNearbyRoomPortals2D(level, state, 0, true, observer,
        1.0f, 1.0f, -1.0f, views));
    CHECK_INT_EQ(1u, views.size());
}

TEST_CASE(RoomPortalStepSharesMovementQueryAndViewAuthority) {
    auto input = config();
    input.templates[0].markers = {{"entry", "portal", {2, 2}}};
    input.templates[1].markers = {{"exit", "portal", {2, 2}}};
    input.fixedTemplates[0] = "plain";
    input.fixedTemplates[3] = "cover";
    input.portalLinks = {{"link", 0, 3, "entry", "exit", true, 1}};
    const auto level = assembleRoomLevel2D(input);
    CHECK_FALSE(level.usedFallback);
    RoomMarkerState2D state{level.generationId, {}};
    const auto& link = level.portalLinks.front();
    RoomPortalStep2D step;
    CHECK(!prepareRoomPortalStep2D(level, state, link.persistentId,
        link.fromMarkerId, true, 2.0f, 3.0f, false, 7, step));
    CHECK(!prepareRoomPortalStep2D(level, state, link.persistentId,
        link.fromMarkerId, true, 2.0f, 3.0f, true, 0, step));
    CHECK(prepareRoomPortalStep2D(level, state, link.persistentId,
        link.fromMarkerId, true, 2.0f, 3.0f, true, 7, step));
    CHECK(validateRoomPortalStep2D(level, state, true, true, 7, step));
    CHECK(!validateRoomPortalStep2D(level, state, true, true, 8, step));
    const RoomPortalPoint2D source{
        (step.transition.sourceCell.x + 0.5f) * 2.0f + 0.25f,
        (step.transition.sourceCell.y + 0.5f) * 3.0f};
    RoomPortalPose2D actor, ray;
    CHECK(projectRoomPortalPose2D(step, source, {2.0f, 0.0f}, actor));
    CHECK(projectRoomPortalPose2D(step, source, {2.0f, 0.0f}, ray));
    CHECK(actor.position.x == ray.position.x);
    CHECK(actor.position.y == ray.position.y);
    CHECK(actor.direction.x == 0.0f && actor.direction.y == 2.0f);
    CHECK(actor.room == step.transition.destinationRoom);
    CHECK(actor.contentVersion == 7);
    RoomPortalView2D view;
    const RoomPortalPoint2D observer{
        (step.transition.sourceCell.x + 0.5f) * 2.0f,
        (step.transition.sourceCell.y + 0.5f) * 3.0f};
    CHECK(projectRoomPortalView2D(step, observer, source, {2.0f, 0.0f},
        2.0f, 3.0f, 0.0f, view));
    CHECK(view.camera.position.x == actor.position.x);
    CHECK(view.camera.position.y == actor.position.y);
    CHECK(view.apertureMax.x - view.apertureMin.x == 2.0f);
    CHECK(view.apertureMax.y - view.apertureMin.y == 3.0f);
    Tilemap published;
    CHECK(applyRoomLevelToTilemap2D(level, published, 2, 3));
    TilemapCollisionQueryAdapter destinationQuery(published);
    RoomPortalRaycast2D queryResult;
    CHECK(raycastRoomPortal2D(level, state, true, true, 7, step,
        destinationQuery, source, {2.0f, 0.0f}, 20.0f,
        CollisionFlags::Solid, queryResult));
    CHECK(queryResult.portalId == link.persistentId);
    CHECK(queryResult.ray.room == actor.room);
    CHECK(queryResult.ray.position.x == actor.position.x);
    CHECK(queryResult.ray.direction.y == actor.direction.y);
    const auto directHit = destinationQuery.raycast(
        {{actor.position.x, actor.position.y},
         {actor.direction.x, actor.direction.y}, 0.0f},
        20.0f, CollisionFlags::Solid);
    CHECK(queryResult.hit.hit == directHit.hit);
    if (directHit.hit) CHECK(queryResult.hit.cell.x == directHit.cell.x
        && queryResult.hit.cell.y == directHit.cell.y);
    const auto acceptedVersion = queryResult.ray.contentVersion;
    CHECK(!raycastRoomPortal2D(level, state, true, true, 8, step,
        destinationQuery, source, {2.0f, 0.0f}, 20.0f,
        CollisionFlags::Solid, queryResult));
    CHECK(queryResult.ray.contentVersion == acceptedVersion);
    CHECK(!projectRoomPortalView2D(step, {0.0f, 0.0f}, source,
        {2.0f, 0.0f}, 2.0f, 3.0f, 0.0f, view));
    CHECK(projectRoomPortalPose2D(step, source, {2.0f, 0.0f}, actor));
    CHECK(removeRoomMarker2D(level, link.toMarkerId, state));
    CHECK(!validateRoomPortalStep2D(level, state, true, true, 7, step));
}

TEST_CASE(RoomMarkersPlanActivationAndKeepRemovedAnchorsAcrossReload) {
    auto input = config();
    input.templates[0].markers = {{"content", "object/chest", {2, 2}}};
    input.templates[1].markers = {{"content", "object/chest", {2, 2}}};
    const auto level = assembleRoomLevel2D(input);
    CHECK_FALSE(level.usedFallback);
    CHECK_INT_EQ(level.rooms.size(), level.markers.size());
    RoomMarkerState2D state{level.generationId, {}};
    CHECK(validateRoomMarkerState2D(level, state));
    RoomMarkerActivationPlan2D plan;
    const std::array<std::uint32_t, 2> active{0, 2};
    CHECK(planRoomMarkerActivation2D(level, state, active, {}, plan));
    CHECK_INT_EQ(2u, plan.create.size());
    CHECK(plan.retireMarkerIds.empty());
    CHECK_INT_EQ(2u, plan.desiredMarkerIds.size());
    auto published = plan.desiredMarkerIds;

    CHECK(removeRoomMarker2D(level, plan.create[0].persistentId, state));
    CHECK(removeRoomMarker2D(level, plan.create[0].persistentId, state));
    CHECK_INT_EQ(1u, state.removedMarkerIds.size());
    CHECK(planRoomMarkerActivation2D(level, state, active, published, plan));
    CHECK(plan.create.empty());
    CHECK_INT_EQ(1u, plan.retireMarkerIds.size());
    CHECK(plan.retireMarkerIds[0] == state.removedMarkerIds[0]);
    published = plan.desiredMarkerIds;
    CHECK(planRoomMarkerActivation2D(level, state, active, published, plan));
    CHECK(plan.create.empty());
    CHECK(plan.retireMarkerIds.empty());

    RoomLevel2D restored;
    CHECK(restoreRoomLevel2D(input, state.generationId, restored));
    CHECK(validateRoomMarkerState2D(restored, state));
    const std::array<std::uint32_t, 1> otherRoom{1};
    CHECK(planRoomMarkerActivation2D(restored, state, otherRoom, published, plan));
    CHECK_INT_EQ(1u, plan.create.size());
    CHECK_INT_EQ(1u, plan.retireMarkerIds.size());
    const auto prior = plan.desiredMarkerIds;

    const std::array<std::uint32_t, 2> duplicateRooms{1, 1};
    CHECK_FALSE(planRoomMarkerActivation2D(restored, state, duplicateRooms,
                                            published, plan));
    CHECK(plan.desiredMarkerIds == prior);
    const std::array<std::string, 1> unknownPublished{"unknown"};
    CHECK_FALSE(planRoomMarkerActivation2D(restored, state, otherRoom,
                                            unknownPublished, plan));
    CHECK(plan.desiredMarkerIds == prior);
    const std::array<std::string, 2> duplicatePublished{
        published[0], published[0]};
    CHECK_FALSE(planRoomMarkerActivation2D(restored, state, otherRoom,
                                            duplicatePublished, plan));
    CHECK(plan.desiredMarkerIds == prior);
    CHECK_FALSE(removeRoomMarker2D(restored, "unknown", state));
    CHECK_INT_EQ(1u, state.removedMarkerIds.size());
    auto changed = state;
    changed.generationId = "other-content";
    CHECK_FALSE(validateRoomMarkerState2D(restored, changed));
    CHECK_FALSE(planRoomMarkerActivation2D(restored, changed, otherRoom,
                                            published, plan));
    changed = state;
    changed.removedMarkerIds.push_back(state.removedMarkerIds[0]);
    CHECK_FALSE(validateRoomMarkerState2D(restored, changed));
}

TEST_CASE(InvalidAuthoredMarkerFallsBackWithoutPublishingPartialContent) {
    auto input = config();
    input.templates[0].markers = {{"same", "actor/patrol", {2, 2}},
                                  {"same", "actor/patrol", {4, 4}}};
    const auto invalid = assembleRoomLevel2D(input);
    CHECK(invalid.usedFallback);
    CHECK(invalid.markers.empty());
    CHECK(validateRoomLevel2D(invalid));
    input.templates[0].markers[1].id = "other";
    input.templates[0].markers[1].cell = {0, 0};
    CHECK(assembleRoomLevel2D(input).usedFallback);
}

TEST_CASE(WeightedTemplatesKeepAuthoredSpecialRoomsPinned) {
    auto input = config();
    const auto uniform = assembleRoomLevel2D(input);
    input.templates[1].selectionWeight = 0;
    input.fixedTemplates[2] = "cover";
    const auto weighted = assembleRoomLevel2D(input);
    const auto again = assembleRoomLevel2D(input);
    CHECK(!weighted.usedFallback);
    CHECK(validateRoomLevel2D(weighted));
    CHECK(weighted.generationId != uniform.generationId);
    CHECK(weighted.generationId == again.generationId);
    CHECK_INT_EQ(4u, weighted.rooms.size());
    for (std::size_t i = 0; i < weighted.rooms.size(); ++i)
        CHECK(weighted.rooms[i].templateId == (i == 2 ? "cover" : "plain"));
    auto changedWeight = input;
    changedWeight.templates[1].selectionWeight = 3;
    CHECK(assembleRoomLevel2D(changedWeight).generationId != weighted.generationId);
    auto invalid = input;
    invalid.templates[0].selectionWeight = 0;
    CHECK(assembleRoomLevel2D(invalid).usedFallback);
    invalid = input;
    invalid.templates[0].selectionWeight = 1001;
    CHECK(assembleRoomLevel2D(invalid).usedFallback);
}

TEST_CASE(AuthoredOccurrenceBoundsKeepRareRoomsWithinQuota) {
    auto input = config();
    const auto legacy = assembleRoomLevel2D(input);
    input.templates[1].minInstances = 1;
    input.templates[1].maxInstances = 1;
    for (std::uint64_t seed = 0; seed < 64; ++seed) {
        input.seed = seed;
        const auto level = assembleRoomLevel2D(input);
        CHECK(!level.usedFallback);
        CHECK(validateRoomLevel2D(level));
        CHECK_INT_EQ(1u, static_cast<std::uint32_t>(std::count_if(
            level.rooms.begin(), level.rooms.end(), [](const RoomInstance2D& room) {
                return room.templateId == "cover";
            })));
        CHECK(level.generationId == assembleRoomLevel2D(input).generationId);
    }
    input.seed = legacy.seed;
    CHECK(assembleRoomLevel2D(input).generationId != legacy.generationId);
    RoomLevel2D restored;
    CHECK(!restoreRoomLevel2D(input, legacy.generationId, restored));
    input.templates[1].minInstances = input.templates[1].maxInstances = 0;
    CHECK(assembleRoomLevel2D(input).generationId == legacy.generationId);
    input.templates[1].maxInstances = 1;
    for (std::uint64_t seed = 0; seed < 32; ++seed) {
        input.seed = seed;
        const auto capped = assembleRoomLevel2D(input);
        CHECK(!capped.usedFallback);
        CHECK(std::count_if(capped.rooms.begin(), capped.rooms.end(),
            [](const RoomInstance2D& room) { return room.templateId == "cover"; }) <= 1);
    }
    input.templates[1].maxInstances = 0;
    input.templates[1].minInstances = 2;
    for (std::uint64_t seed = 0; seed < 32; ++seed) {
        input.seed = seed;
        const auto required = assembleRoomLevel2D(input);
        CHECK(!required.usedFallback);
        CHECK(std::count_if(required.rooms.begin(), required.rooms.end(),
            [](const RoomInstance2D& room) { return room.templateId == "cover"; }) >= 2);
    }
}

TEST_CASE(OccurrenceBoundsIncludePinnedAndRejectImpossibleAuthoring) {
    auto input = config();
    input.templates[1].selectionWeight = 0;
    input.templates[1].minInstances = 1;
    input.templates[1].maxInstances = 1;
    input.fixedTemplates[2] = "cover";
    const auto level = assembleRoomLevel2D(input);
    CHECK(!level.usedFallback);
    CHECK(level.rooms[2].templateId == "cover");
    for (std::size_t i = 0; i < level.rooms.size(); ++i)
        if (i != 2) CHECK(level.rooms[i].templateId == "plain");

    auto invalid = input;
    invalid.fixedTemplates[0] = "cover";
    CHECK(assembleRoomLevel2D(invalid).usedFallback);
    invalid = input;
    invalid.fixedTemplates.clear();
    CHECK(assembleRoomLevel2D(invalid).usedFallback);
    invalid = input;
    invalid.templates[1].minInstances = 2;
    CHECK(assembleRoomLevel2D(invalid).usedFallback);
    invalid = input;
    invalid.templates[0].maxInstances = 1;
    CHECK(assembleRoomLevel2D(invalid).usedFallback);
}

TEST_CASE(BoundedRoomShapesKeepRewardGateReachable) {
    for (const auto shape : {1u, 2u, 3u, 4u}) {
        auto input = config();
        input.roomColumns = shape == 1 ? 1u : shape == 2 ? 3u : shape == 3 ? 2u : 4u;
        input.roomRows = shape == 1 ? 3u : shape == 2 ? 1u : shape == 3 ? 2u : 4u;
        for (std::uint64_t seed = 0; seed < 32; ++seed) {
            input.seed = seed;
            const auto level = assembleRoomLevel2D(input);
            CHECK(!level.usedFallback);
            CHECK(validateRoomLevel2D(level));
            CHECK_INT_EQ(input.roomColumns * input.roomRows, level.rooms.size());
        }
    }
}

TEST_CASE(LargerLayoutsCanPinAuthoredRoomsWithoutChangingSeededIdentity) {
    auto input = config();
    input.roomColumns = input.roomRows = 8;
    input.fixedTemplates = {{0, "cover"}, {63, "plain"}};
    const auto first = assembleRoomLevel2D(input);
    CHECK(!first.usedFallback);
    CHECK(validateRoomLevel2D(first));
    CHECK_INT_EQ(64u, first.rooms.size());
    CHECK_INT_EQ(63u, first.connections.size());
    CHECK(first.rooms.front().templateId == "cover");
    CHECK(first.rooms.back().templateId == "plain");
    Tilemap map;
    CHECK(applyRoomLevelToTilemap2D(first, map, 16, 16));
    CHECK_INT_EQ(first.width, map.cols);
    auto changed = input;
    changed.fixedTemplates[63] = "cover";
    const auto second = assembleRoomLevel2D(changed);
    CHECK(!second.usedFallback);
    CHECK(first.generationId != second.generationId);
    RoomLevel2D restored = first;
    CHECK(!restoreRoomLevel2D(changed, first.generationId, restored));
    CHECK(restored.generationId == first.generationId);
    changed.fixedTemplates[63] = "missing";
    CHECK(assembleRoomLevel2D(changed).usedFallback);
    changed = input;
    changed.fixedTemplates[64] = "plain";
    CHECK(assembleRoomLevel2D(changed).usedFallback);
}

TEST_CASE(TilemapCollisionHandoffAndGateUnlock) {
    const auto level = assembleRoomLevel2D(config());
    Tilemap map;
    CHECK(applyRoomLevelToTilemap2D(level, map, 16, 16));
    TilemapCollisionQueryAdapter query(map);
    CHECK(query.flagsAt(level.gate) == CollisionFlags::Solid);
    CHECK(query.flagsAt(level.start) == CollisionFlags::Empty);
    CHECK(query.flagsAt({0, 0}) == CollisionFlags::Solid);
    TileRect dirty{-5, -5, -4, -4};
    CHECK(editRoomTile2D(level, map, level.gate, level.floorTileId, dirty));
    CHECK(dirty.x0 == level.gate.x && dirty.y0 == level.gate.y
          && dirty.x1 == level.gate.x + 1 && dirty.y1 == level.gate.y + 1);
    CHECK(query.flagsAt(level.gate) == CollisionFlags::Empty);
    CHECK(editRoomTile2D(level, map, level.gate, level.floorTileId, dirty));
    CHECK(isEmpty(dirty));
    dirty = {-5, -5, -4, -4};
    CHECK(!editRoomTile2D(level, map, {-1, 0}, level.wallTileId, dirty));
    CHECK(dirty.x0 == -5);
    CHECK(!editRoomTile2D(level, map, level.gate, 999, dirty));
    CHECK(dirty.x0 == -5);
}

TEST_CASE(RoomGateEditPublishesJournalRevisionForAllConsumers) {
    const auto level = assembleRoomLevel2D(config());
    Tilemap map;
    CHECK(applyRoomLevelToTilemap2D(level, map, 16, 16));
    TilemapCollisionQueryAdapter query(map);
    TileEditJournal2D journal(map);
    const auto before = journal.token();
    TileRect dirty{-5, -5, -4, -4};
    CHECK(editRoomTileWithJournal2D(level, journal, before, level.gate,
        level.gateTileId, level.floorTileId, dirty) == TileEditStatus2D::Ok);
    CHECK(query.flagsAt(level.gate) == CollisionFlags::Empty);
    CHECK(dirty.x0 == level.gate.x && dirty.y0 == level.gate.y
          && dirty.x1 == level.gate.x + 1 && dirty.y1 == level.gate.y + 1);
    CHECK(journal.token().revision == before.revision + 1);
    const auto render = journal.changesSince(before);
    const auto collision = journal.changesSince(before);
    CHECK(render.status == TileEditStatus2D::Ok);
    CHECK_INT_EQ(1u, render.chunks.size());
    CHECK_INT_EQ(render.chunks.size(), collision.chunks.size());
    CHECK(render.chunks[0].x == collision.chunks[0].x
          && render.chunks[0].y == collision.chunks[0].y);
    CHECK(render.chunks[0].x == level.gate.x / 32
          && render.chunks[0].y == level.gate.y / 32);

    dirty = {-5, -5, -4, -4};
    CHECK(editRoomTileWithJournal2D(level, journal, before, level.gate,
        level.floorTileId, level.gateTileId, dirty)
        == TileEditStatus2D::Conflict);
    CHECK(dirty.x0 == -5 && query.flagsAt(level.gate) == CollisionFlags::Empty);
    CHECK(editRoomTileWithJournal2D(level, journal, journal.token(), level.gate,
        level.gateTileId, level.wallTileId, dirty)
        == TileEditStatus2D::Conflict);
    CHECK(dirty.x0 == -5);
    const auto current = journal.token();
    CHECK(editRoomTileWithJournal2D(level, journal, current, level.gate,
        level.floorTileId, level.floorTileId, dirty)
        == TileEditStatus2D::Ok);
    CHECK(isEmpty(dirty) && journal.token() == current);
    dirty = {-5, -5, -4, -4};
    CHECK(editRoomTileWithJournal2D(level, journal, current, level.gate,
        level.floorTileId, 999, dirty) == TileEditStatus2D::Invalid);
    CHECK(dirty.x0 == -5);
}

TEST_CASE(InvalidAuthoringGetsDeterministicFallback) {
    auto input = config();
    input.templates[0].cells[3 * 7 + 3] = 1;
    const auto a = assembleRoomLevel2D(input);
    const auto b = assembleRoomLevel2D(input);
    CHECK(a.usedFallback);
    CHECK(!a.diagnostic.empty());
    CHECK(validateRoomLevel2D(a));
    CHECK(a.cells == b.cells);
    CHECK(a.generationId == b.generationId);
    CHECK_INT_EQ(3u, a.rooms.size());
}

TEST_CASE(ChangingContentChangesGenerationIdentity) {
    auto input = config();
    const auto base = assembleRoomLevel2D(input);
    input.seed += 1;
    const auto changedSeed = assembleRoomLevel2D(input);
    CHECK(base.generationId != changedSeed.generationId);
    input.seed -= 1;
    input.templates[1].cells[1 * 7 + 2] = 1;
    const auto changedContent = assembleRoomLevel2D(input);
    CHECK(base.generationId != changedContent.generationId);
    CHECK(!changedContent.usedFallback);
}

TEST_CASE(RestorationChecksSavedIdentityAndLeavesOldOutputOnMismatch) {
    auto input = config();
    const auto saved = assembleRoomLevel2D(input);
    RoomLevel2D restored;
    std::string error;
    CHECK(restoreRoomLevel2D(input, saved.generationId, restored, &error));
    CHECK(restored.cells == saved.cells);
    input.templates[0].cells[1 * 7 + 1] = 1;
    const auto oldId = restored.generationId;
    CHECK(!restoreRoomLevel2D(input, saved.generationId, restored, &error));
    CHECK(!error.empty());
    CHECK(restored.generationId == oldId);
}

TEST_CASE(ValidationRejectsBypassAndFailedTilemapImportDoesNotMutate) {
    const auto level = assembleRoomLevel2D(config());
    auto bypass = level;
    bypass.cells[static_cast<std::size_t>(level.gate.y) * level.width + level.gate.x] = 0;
    CHECK(!validateRoomLevel2D(bypass));
    Tilemap map;
    CHECK(applyRoomLevelToTilemap2D(level, map, 8, 8));
    const auto priorWidth = map.cols;
    const auto priorGate = map.getTile(level.gate);
    CHECK(!applyRoomLevelToTilemap2D(bypass, map, 8, 8));
    CHECK_INT_EQ(priorWidth, map.cols);
    CHECK_INT_EQ(priorGate, map.getTile(level.gate));
}

TEST_CASE(ValidationRejectsDisconnectedOrForgedRoomGraph) {
    const auto level = assembleRoomLevel2D(config());
    CHECK(validateRoomLevel2D(level));
    auto duplicateEdge = level;
    duplicateEdge.connections.back() = duplicateEdge.connections.front();
    CHECK(!validateRoomLevel2D(duplicateEdge));
    auto duplicateRoom = level;
    duplicateRoom.rooms.back().persistentId = duplicateRoom.rooms.front().persistentId;
    CHECK(!validateRoomLevel2D(duplicateRoom));
    auto shiftedRoom = level;
    shiftedRoom.rooms.back().origin.x += 1;
    CHECK(!validateRoomLevel2D(shiftedRoom));
    auto remoteDoor = level;
    remoteDoor.connections.front().doorway = remoteDoor.start;
    CHECK(!validateRoomLevel2D(remoteDoor));
}

TEST_CASE(CapturesExistingAuthoredTilemapTransactionally) {
    const auto authored = plainRoom("authored");
    Tilemap source;
    source.cols = source.rows = 7;
    source.defaultTileId = 1;
    for (std::uint32_t y = 0; y < 7; ++y)
        for (std::uint32_t x = 0; x < 7; ++x)
            source.setTile(TileCoord{static_cast<std::int32_t>(x), static_cast<std::int32_t>(y)},
                           authored.cells[y * 7 + x]);
    RoomTemplate2D draft;
    draft.id = "authored";
    draft.northCol = draft.southCol = draft.eastRow = draft.westRow = 3;
    CHECK(captureRoomTemplateFromTilemap2D(source, 0, 1, draft));
    CHECK(draft.cells == authored.cells);
    const auto previous = draft.cells;
    source.setTile(TileCoord{3, 3}, 9);
    CHECK(!captureRoomTemplateFromTilemap2D(source, 0, 1, draft));
    CHECK(draft.cells == previous);
}
TEST_SUITE_END

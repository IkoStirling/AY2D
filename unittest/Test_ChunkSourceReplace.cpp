#include "AY2D/InMemoryTilemapChunkSource.h"
#include "AY2D/Tilemap.h"
#include "AYTest.h"

#include <limits>

using namespace ayt::ay2d;

namespace {
ChunkData chunk(ChunkCoord coord, uint16_t tileId) {
    ChunkData data;
    data.coord = coord;
    data.mode = TileIdPackMode::Narrow16;
    data.tileIds16.assign(16u * 16u, tileId);
    return data;
}
} // namespace

TEST_SUITE(ChunkSourceReplaceSuite)

TEST_CASE(ReplacementBumpsVersionAndTouchesOnlyTarget) {
    InMemoryTilemapChunkSource source{2u};
    CHECK(source.put({0, 0}, chunk({0, 0}, 1u)));
    CHECK(source.put({1, 0}, chunk({1, 0}, 2u)));
    const auto before = source.counters().snapshot();
    CHECK(source.replaceChunk({0, 0}, chunk({0, 0}, 3u)));
    const auto after = source.counters().snapshot();
    CHECK_INT_EQ(after.chunk_resident_count, before.chunk_resident_count);
    CHECK_INT_EQ(after.evictions_lru, before.evictions_lru);
    CHECK_INT_EQ(after.chunk_io_bytes,
        before.chunk_io_bytes + 16u * 16u * sizeof(uint16_t));
    CHECK(source.put({2, 0}, chunk({2, 0}, 4u)));
    CHECK(source.isResident({0, 0}));
    CHECK_FALSE(source.isResident({1, 0}));
    CHECK(source.isResident({2, 0}));
    ChunkData delivered;
    CHECK(source.tryGetChunk({0, 0}, delivered));
    CHECK_INT_EQ(delivered.tileIds16.front(), 3u);
    CHECK_INT_EQ(delivered.versionStamp, 1u);
}

TEST_CASE(InvalidReplacementPreservesPayloadVersionAndCounters) {
    InMemoryTilemapChunkSource source;
    auto original = chunk({0, 0}, 5u);
    original.versionStamp = 7u;
    CHECK(source.put({0, 0}, original));
    const auto before = source.counters().snapshot();

    CHECK_FALSE(source.replaceChunk({1, 0}, chunk({1, 0}, 6u)));
    CHECK_FALSE(source.replaceChunk({0, 0}, chunk({1, 0}, 6u)));
    auto wide = chunk({0, 0}, 6u);
    wide.mode = TileIdPackMode::Wide32;
    wide.tileIds16.clear();
    wide.tileIds32.assign(16u * 16u, 6u);
    CHECK_FALSE(source.replaceChunk({0, 0}, wide));
    auto shortChunk = chunk({0, 0}, 6u);
    shortChunk.tileIds16.pop_back();
    CHECK_FALSE(source.replaceChunk({0, 0}, shortChunk));
    auto mixed = chunk({0, 0}, 6u);
    mixed.tileIds32.push_back(1u);
    CHECK_FALSE(source.replaceChunk({0, 0}, mixed));

    ChunkData delivered;
    CHECK(source.tryGetChunk({0, 0}, delivered));
    CHECK_INT_EQ(delivered.tileIds16.front(), 5u);
    CHECK_INT_EQ(delivered.versionStamp, 7u);
    const auto after = source.counters().snapshot();
    CHECK_INT_EQ(after.chunk_io_bytes, before.chunk_io_bytes);
    CHECK_INT_EQ(after.chunk_resident_count, before.chunk_resident_count);
    CHECK_INT_EQ(after.evictions_lru, before.evictions_lru);

    InMemoryTilemapChunkSource overflow;
    original.versionStamp = (std::numeric_limits<uint64_t>::max)();
    CHECK(overflow.put({0, 0}, original));
    CHECK_FALSE(overflow.replaceChunk({0, 0}, chunk({0, 0}, 9u)));
    CHECK(overflow.tryGetChunk({0, 0}, delivered));
    CHECK_INT_EQ(delivered.tileIds16.front(), 5u);
    CHECK_INT_EQ(delivered.versionStamp,
        (std::numeric_limits<uint64_t>::max)());
}

TEST_CASE(ReplacementCanRefreshOneFiniteMapRectangle) {
    InMemoryTilemapChunkSource source;
    Tilemap map;
    map.resizeGrid(32u, 16u, TileIdPackMode::Narrow16);
    CHECK(source.put({0, 0}, chunk({0, 0}, 1u)));
    CHECK(source.put({1, 0}, chunk({1, 0}, 2u)));
    CHECK(loadChunkFromSource(map, &source, {0, 0}));
    CHECK(loadChunkFromSource(map, &source, {1, 0}));
    const auto before = map.counters.snapshot();
    CHECK(source.replaceChunk({1, 0}, chunk({1, 0}, 9u)));
    CHECK(loadChunkFromSource(map, &source, {1, 0}));
    CHECK_INT_EQ(map.getTile(TileCoord{0, 0}), 1u);
    CHECK_INT_EQ(map.getTile(TileCoord{15, 15}), 1u);
    CHECK_INT_EQ(map.getTile(TileCoord{16, 0}), 9u);
    CHECK_INT_EQ(map.getTile(TileCoord{31, 15}), 9u);
    const auto after = map.counters.snapshot();
    CHECK_INT_EQ(after.tiles_resident, before.tiles_resident);
    CHECK_INT_EQ(after.tiles_mutated, before.tiles_mutated + 1u);
}

TEST_SUITE_END

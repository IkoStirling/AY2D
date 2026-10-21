// Finite Tilemap CPU chunk assembly, design.md §13.53.
#include "AY2D/Tilemap.h"

#include "AY2D/ChunkData.h"
#include "AY2D/InMemoryTilemapChunkSource.h"
#include "AY2D/TileLoadState.h"
#include "AYTest.h"

using namespace ayt::ay2d;

namespace {
ChunkData narrowChunk(ChunkCoord coord, uint16_t value) {
    ChunkData chunk;
    chunk.coord = coord;
    chunk.mode = TileIdPackMode::Narrow16;
    chunk.tileIds16.assign(16u * 16u, value);
    return chunk;
}

ChunkData wideChunk(ChunkCoord coord, uint32_t value) {
    ChunkData chunk;
    chunk.coord = coord;
    chunk.mode = TileIdPackMode::Wide32;
    chunk.tileIds32.assign(16u * 16u, value);
    return chunk;
}
} // namespace

TEST_SUITE(TilemapChunkAssemblySuite)
    TEST_CASE(SequentialChunksPatchOnlyTheirCoordinates) {
        Tilemap map;
        map.resizeGrid(32u, 32u, TileIdPackMode::Narrow16);
        map.defaultTileId = 9u;
        InMemoryTilemapChunkSource source;
        const ChunkCoord first{0, 0};
        const ChunkCoord second{1, 0};
        const ChunkCoord third{0, 1};
        CHECK(source.put(first, narrowChunk(first, 1u)));
        CHECK(source.put(second, narrowChunk(second, 2u)));
        CHECK(source.put(third, narrowChunk(third, 3u)));

        const auto before = map.counters.snapshot();
        CHECK(loadChunkFromSource(map, &source, first));
        CHECK_INT_EQ(map.getTile(TileCoord{0, 0}), 1u);
        CHECK_INT_EQ(map.getTile(TileCoord{15, 15}), 1u);
        CHECK_INT_EQ(map.getTile(TileCoord{16, 0}), 9u);
        CHECK_INT_EQ(map.tileIds16.size(), 32u * 32u);

        CHECK(loadChunkFromSource(map, &source, second));
        CHECK(loadChunkFromSource(map, &source, third));
        CHECK_INT_EQ(map.getTile(TileCoord{0, 0}), 1u);
        CHECK_INT_EQ(map.getTile(TileCoord{16, 0}), 2u);
        CHECK_INT_EQ(map.getTile(TileCoord{0, 16}), 3u);
        CHECK_INT_EQ(map.getTile(TileCoord{31, 31}), 9u);
        const auto after = map.counters.snapshot();
        CHECK_INT_EQ(after.tiles_resident, 32u * 32u);
        CHECK_INT_EQ(after.tiles_mutated, before.tiles_mutated + 3u);

        map.setTile(TileCoord{20, 20}, 42u);
        InMemoryTilemapChunkSource refreshedSource;
        CHECK(refreshedSource.put(second, narrowChunk(second, 4u)));
        CHECK(loadChunkFromSource(map, &refreshedSource, second));
        CHECK_INT_EQ(map.getTile(TileCoord{16, 0}), 4u);
        CHECK_INT_EQ(map.getTile(TileCoord{0, 0}), 1u);
        CHECK_INT_EQ(map.getTile(TileCoord{20, 20}), 42u);
    }

    TEST_CASE(EdgeChunkClipsWithoutShiftingPayloadRows) {
        Tilemap map;
        map.resizeGrid(20u, 18u, TileIdPackMode::Narrow16);
        map.defaultTileId = 7u;
        const ChunkCoord edge{1, 1};
        auto chunk = narrowChunk(edge, 0u);
        for (uint32_t row = 0; row < 16u; ++row) {
            for (uint32_t col = 0; col < 16u; ++col) {
                chunk.tileIds16[row * 16u + col] =
                    static_cast<uint16_t>(100u + row * 16u + col);
            }
        }
        InMemoryTilemapChunkSource source;
        CHECK(source.put(edge, chunk));
        CHECK(loadChunkFromSource(map, &source, edge));
        CHECK_INT_EQ(map.getTile(TileCoord{16, 16}), 100u);
        CHECK_INT_EQ(map.getTile(TileCoord{19, 16}), 103u);
        CHECK_INT_EQ(map.getTile(TileCoord{16, 17}), 116u);
        CHECK_INT_EQ(map.getTile(TileCoord{19, 17}), 119u);
        CHECK_INT_EQ(map.getTile(TileCoord{15, 17}), 7u);
        CHECK_INT_EQ(map.getTile(TileCoord{19, 15}), 7u);
        CHECK_INT_EQ(map.tileIds16.size(), 20u * 18u);
    }

    TEST_CASE(WideChunkKeepsFullTileIdsAndEarlierChunk) {
        Tilemap map;
        map.resizeGrid(32u, 16u, TileIdPackMode::Wide32);
        map.defaultTileId = 100000u;
        InMemoryTilemapChunkSource source;
        CHECK(source.put(ChunkCoord{1, 0}, wideChunk({1, 0}, 0x12345678u)));
        CHECK(source.put(ChunkCoord{0, 0}, wideChunk({0, 0}, 0x87654321u)));
        CHECK(loadChunkFromSource(map, &source, ChunkCoord{1, 0}));
        CHECK_INT_EQ(map.getTile(TileCoord{0, 0}), 100000u);
        CHECK(loadChunkFromSource(map, &source, ChunkCoord{0, 0}));
        CHECK_INT_EQ(map.getTile(TileCoord{0, 0}), 0x87654321u);
        CHECK_INT_EQ(map.getTile(TileCoord{16, 0}), 0x12345678u);
        CHECK(map.tileIds16.empty());
    }

    TEST_CASE(InvalidDeliveriesPreserveCellsAndCounters) {
        Tilemap map;
        map.resizeGrid(32u, 32u, TileIdPackMode::Narrow16);
        InMemoryTilemapChunkSource source;
        CHECK(source.put({0, 0}, narrowChunk({0, 0}, 5u)));
        CHECK(loadChunkFromSource(map, &source, {0, 0}));
        const auto cells = map.tileIds16;
        const auto before = map.counters.snapshot();

        auto shortChunk = narrowChunk({1, 0}, 6u);
        shortChunk.tileIds16.pop_back();
        CHECK(source.put({1, 0}, shortChunk));
        CHECK_FALSE(loadChunkFromSource(map, &source, {1, 0}));
        CHECK(map.loadState == TileLoadState::Failed);

        auto mixed = narrowChunk({0, 1}, 6u);
        mixed.tileIds32.push_back(1u);
        CHECK(source.put({0, 1}, mixed));
        CHECK_FALSE(loadChunkFromSource(map, &source, {0, 1}));

        CHECK(source.put({1, 1}, narrowChunk({0, 0}, 6u)));
        CHECK_FALSE(loadChunkFromSource(map, &source, {1, 1}));

        CHECK_FALSE(loadChunkFromSource(map, &source, {-1, 0}));
        CHECK_FALSE(loadChunkFromSource(map, &source, {2, 0}));
        CHECK(map.tileIds16 == cells);
        const auto after = map.counters.snapshot();
        CHECK_INT_EQ(after.tiles_resident, before.tiles_resident);
        CHECK_INT_EQ(after.tiles_mutated, before.tiles_mutated);

        InMemoryTilemapChunkSource correctedSource;
        CHECK(correctedSource.put({1, 0}, narrowChunk({1, 0}, 8u)));
        CHECK(loadChunkFromSource(map, &correctedSource, {1, 0}));
        CHECK(map.loadState == TileLoadState::Loaded);
        CHECK_INT_EQ(map.getTile(TileCoord{0, 0}), 5u);
        CHECK_INT_EQ(map.getTile(TileCoord{16, 0}), 8u);
    }
TEST_SUITE_END

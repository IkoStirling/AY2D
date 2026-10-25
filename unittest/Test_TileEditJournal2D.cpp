#include "AY2D/TileEditJournal2D.h"
#include "AYTest.h"

#include <vector>

using namespace ayt::ay2d;

TEST_SUITE(TileEditJournal2DSuite)

    TEST_CASE(BatchPublishesOneRevisionAndDirtyChunks) {
        Tilemap map;
        map.cols = map.rows = 96;
        map.defaultTileId = 7;
        TileEditJournal2D journal(map);
        const auto initial = journal.token();
        const std::vector<TileEdit2D> edits{
            {{1, 2}, 7, 3}, {{31, 31}, 7, 4},
            {{32, 0}, 7, 5}, {{64, 64}, 7, 6}};
        CHECK(journal.apply(initial, edits) == TileEditStatus2D::Ok);
        CHECK(journal.token().revision == 1);
        CHECK(map.getTile(TileCoord{1, 2}) == 3);
        CHECK(map.getTile(TileCoord{95, 95}) == 7);
        CHECK(map.counters.tiles_mutated.load() == 1);
        CHECK(map.counters.tiles_resident.load() == 96u * 96u);
        const auto delta = journal.changesSince(initial);
        CHECK(delta.status == TileEditStatus2D::Ok);
        CHECK(delta.chunks.size() == 3);
        CHECK(delta.chunks[0].x == 0 && delta.chunks[0].y == 0);
        CHECK(delta.chunks[1].x == 1 && delta.chunks[1].y == 0);
        CHECK(delta.chunks[2].x == 2 && delta.chunks[2].y == 2);
        CHECK(journal.changesSince(journal.token()).chunks.empty());
        CHECK(journal.apply(journal.token(),
            std::vector<TileEdit2D>{{{1, 2}, 3, 3}}) == TileEditStatus2D::Ok);
        CHECK(journal.token().revision == 1); // No effective edit.
    }

    TEST_CASE(InvalidAndStaleBatchesLeaveAllCellsAlone) {
        Tilemap map;
        map.cols = map.rows = 3;
        TileEditJournal2D journal(map);
        const auto token = journal.token();
        CHECK(journal.apply(token, std::vector<TileEdit2D>{
            {{0, 0}, 0, 1}, {{1, 1}, 9, 2}}) == TileEditStatus2D::Conflict);
        CHECK(map.tileIds16.empty() && journal.token() == token);
        CHECK(journal.apply(token, std::vector<TileEdit2D>{
            {{0, 0}, 0, 1}, {{0, 0}, 0, 2}}) == TileEditStatus2D::Invalid);
        CHECK(journal.apply(token, std::vector<TileEdit2D>{
            {{0, 0}, 0, 1}, {{3, 0}, 0, 2}}) == TileEditStatus2D::Invalid);
        CHECK(journal.apply(token, std::vector<TileEdit2D>{
            {{0, 0}, 0, 0x10000u}}) == TileEditStatus2D::Invalid);
        CHECK(map.tileIds16.empty() && map.counters.tiles_mutated.load() == 0);
        CHECK(journal.apply(token, std::vector<TileEdit2D>{
            {{0, 0}, 0, 1}}) == TileEditStatus2D::Ok);
        CHECK(journal.apply(token, std::vector<TileEdit2D>{
            {{1, 0}, 0, 2}}) == TileEditStatus2D::Conflict);
        CHECK(map.getTile(TileCoord{1, 0}) == 0);
    }

    TEST_CASE(HistoryOverflowAndExternalMutationDemandFullRefresh) {
        Tilemap map;
        map.cols = 64; map.rows = 1;
        TileEditJournal2D journal(map);
        const auto first = journal.token();
        for (std::size_t i = 0; i < TileEditJournal2D::kHistoryRevisions + 1; ++i) {
            const auto old = static_cast<std::uint32_t>(i % 2);
            CHECK(journal.apply(journal.token(),
                std::vector<TileEdit2D>{{{0, 0}, old, 1u - old}})
                == TileEditStatus2D::Ok);
        }
        CHECK(journal.changesSince(first).status == TileEditStatus2D::FullRefresh);
        CHECK(journal.changesSince({first.generation, 1}).status
            == TileEditStatus2D::Ok);
        map.setTile(TileCoord{4, 0}, 9);
        CHECK(journal.changesSince(journal.token()).status
            == TileEditStatus2D::ExternalMutation);
        CHECK(journal.apply(journal.token(),
            std::vector<TileEdit2D>{{{0, 0}, 1, 4}})
            == TileEditStatus2D::ExternalMutation);
        const auto old = journal.token();
        CHECK(journal.resetBaseline());
        CHECK(journal.changesSince(old).status == TileEditStatus2D::FullRefresh);
        CHECK(journal.apply(journal.token(),
            std::vector<TileEdit2D>{{{4, 0}, 9, 10}}) == TileEditStatus2D::Ok);
    }

    TEST_CASE(WideTilesAndEditBudget) {
        Tilemap map;
        map.cols = 2; map.rows = 1;
        map.mode = TileIdPackMode::Wide32;
        TileEditJournal2D journal(map);
        CHECK(journal.apply(journal.token(),
            std::vector<TileEdit2D>{{{1, 0}, 0, 0x10000u}})
            == TileEditStatus2D::Ok);
        CHECK(map.getTile(TileCoord{1, 0}) == 0x10000u);
        CHECK(journal.apply(journal.token(),
            std::vector<TileEdit2D>(TileEditJournal2D::kMaxEdits + 1))
            == TileEditStatus2D::Capacity);
        CHECK(map.getTile(TileCoord{1, 0}) == 0x10000u);
    }

TEST_SUITE_END

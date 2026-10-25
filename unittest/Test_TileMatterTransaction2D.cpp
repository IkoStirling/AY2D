#include "AY2D/TileMatterTransaction2D.h"
#include "AYTest.h"

#include <array>

using namespace ayt::ay2d;

TEST_SUITE(TileMatterTransaction2DSuite)

    TEST_CASE(PublishesBothStatesAndDirtyChunks) {
        Tilemap map;
        map.cols = 64; map.rows = 1;
        TileEditJournal2D journal(map);
        MatterGrid2D matter;
        CHECK(matter.initialize(64, 1) == MatterError2D::None);
        const std::array<TileMatterEdit2D, 2> edits{{
            {{{31, 0}, 0, 1}, {}, {0, 0, 7, true}},
            {{{32, 0}, 0, 1}, {}, {0, 0, 9, true}}
        }};
        const auto first = journal.token();
        const auto result = applyTileMatterEdits(journal, matter, first, edits);
        CHECK(result.committed);
        CHECK(result.tileStatus == TileEditStatus2D::Ok);
        CHECK(result.matterStatus == MatterError2D::None);
        CHECK(result.token.revision == 1);
        CHECK(result.matterChunks.size() == 2);
        CHECK(result.matterChunks[0].x == 0);
        CHECK(result.matterChunks[1].x == 1);
        CHECK(map.getTile(TileCoord{31, 0}) == 1);
        CHECK(matter.cell({32, 0})->solid);
        CHECK(matter.cell({32, 0})->heat == 9);
        CHECK(journal.changesSince(first).chunks.size() == 2);
        CHECK(matter.tick() == 0);
    }

    TEST_CASE(RejectsStaleAndInvalidWithoutPartialPublication) {
        Tilemap map;
        map.cols = map.rows = 2;
        TileEditJournal2D journal(map);
        MatterGrid2D matter;
        CHECK(matter.initialize(2, 2) == MatterError2D::None);
        const auto stale = journal.token();
        CHECK(journal.apply(stale, std::vector<TileEdit2D>{{{0, 0}, 0, 2}})
            == TileEditStatus2D::Ok);
        const auto before = matter.checksum();
        const std::array<TileMatterEdit2D, 1> edit{{
            {{{1, 0}, 0, 3}, {}, {0, 0, 5, true}}
        }};
        const auto conflict = applyTileMatterEdits(journal, matter, stale, edit);
        CHECK(!conflict.committed);
        CHECK(conflict.tileStatus == TileEditStatus2D::Conflict);
        CHECK(map.getTile(TileCoord{1, 0}) == 0 && matter.checksum() == before);

        CHECK(matter.setCell({1, 0}, {4, 0, 0, false}) == MatterError2D::None);
        const auto changed = matter.checksum();
        const auto mismatch = applyTileMatterEdits(journal, matter, journal.token(), edit);
        CHECK(!mismatch.committed);
        CHECK(mismatch.tileStatus == TileEditStatus2D::Conflict);
        CHECK(map.getTile(TileCoord{1, 0}) == 0 && matter.checksum() == changed);

        const std::array<TileMatterEdit2D, 1> invalid{{
            {{{1, 0}, 0, 3}, {4, 0, 0, false}, {4, 0, 0, true}}
        }};
        const auto rejected = applyTileMatterEdits(journal, matter, journal.token(), invalid);
        CHECK(!rejected.committed);
        CHECK(rejected.matterStatus == MatterError2D::Invalid);
        CHECK(map.getTile(TileCoord{1, 0}) == 0 && matter.checksum() == changed);
    }

    TEST_CASE(NoOpAndExternalMutation) {
        Tilemap map;
        map.cols = map.rows = 1;
        TileEditJournal2D journal(map);
        MatterGrid2D matter;
        CHECK(matter.initialize(1, 1) == MatterError2D::None);
        const auto token = journal.token();
        const std::array<TileMatterEdit2D, 1> forbidden{{
            {{{0, 0}, 0, 0}, {}, {0, 0, 1, false}}
        }};
        CHECK(!applyTileMatterEdits(journal, matter, token, forbidden).committed);
        CHECK(journal.token() == token);
        const std::array<TileMatterEdit2D, 1> noOp{{
            {{{0, 0}, 0, 0}, {}, {}}
        }};
        CHECK(applyTileMatterEdits(journal, matter, token, noOp).committed);
        CHECK(journal.token() == token);
        map.setTile(TileCoord{0, 0}, 5);
        const auto rejected = applyTileMatterEdits(journal, matter, token, noOp);
        CHECK(!rejected.committed);
        CHECK(rejected.tileStatus == TileEditStatus2D::ExternalMutation);
        CHECK(matter.cell({0, 0})->heat == 0);
    }

TEST_SUITE_END

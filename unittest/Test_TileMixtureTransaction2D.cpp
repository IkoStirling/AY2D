#include "AY2D/TileMixtureTransaction2D.h"
#include "AYTest.h"

#include <array>

using namespace ayt::ay2d;

TEST_SUITE(TileMixtureTransaction2DSuite)

TEST_CASE(conserved_displacement_publishes_tile_and_matter_chunks) {
    Tilemap map;
    map.cols = 64; map.rows = 1;
    TileEditJournal2D journal(map);
    MatterMixture2D matter;
    const std::array<std::uint32_t, 2> species{10, 20};
    CHECK(matter.initialize(64, 1, species) == MatterError2D::None);
    MixtureCell2D source;
    source.gas[0] = 10; source.liquid[1] = 8; source.heat = 20;
    CHECK(matter.setCell({31, 0}, source) == MatterError2D::None);
    MixtureCell2D wall; wall.solid = true;
    MixtureCell2D receiver = source;
    const std::array<TileMixtureEdit2D, 2> edits{{
        {{{31, 0}, 0, 1}, source, wall},
        {{{32, 0}, 0, 0}, {}, receiver}
    }};
    const auto before = captureTileMixtureToken2D(journal, matter);
    const auto result = applyTileMixtureEdits2D(journal, matter, before, edits);
    CHECK(result.committed);
    CHECK(result.status == TileMixtureStatus2D::Ok);
    CHECK(result.token.tile.revision == before.tile.revision + 1);
    CHECK(result.token.matterChecksum == matter.checksum());
    CHECK(result.matterChunks.size() == 2);
    CHECK(result.matterChunks[0].x == 0 && result.matterChunks[1].x == 1);
    CHECK(map.getTile(TileCoord{31, 0}) == 1);
    CHECK(matter.cell({31, 0})->solid);
    CHECK(matter.cell({32, 0})->gas[0] == 10);
    CHECK(matter.cell({32, 0})->liquid[1] == 8);
    CHECK(result.gasDelta[0] == 0 && result.liquidDelta[1] == 0);
    CHECK(result.heatDelta == 0);
    CHECK(journal.changesSince(before.tile).chunks.size() == 1);
    const auto replay = applyTileMixtureEdits2D(journal, matter, before, edits);
    CHECK_FALSE(replay.committed);
    CHECK(replay.status == TileMixtureStatus2D::StaleTile);
}

TEST_CASE(explicit_source_sink_reports_species_deltas_and_refuses_implicit_loss) {
    Tilemap map; map.cols = map.rows = 1;
    TileEditJournal2D journal(map);
    MatterMixture2D matter;
    const std::array<std::uint32_t, 2> species{1, 2};
    CHECK(matter.initialize(1, 1, species) == MatterError2D::None);
    MixtureCell2D initial;
    initial.gas[1] = 9; initial.heat = 30;
    CHECK(matter.setCell({0, 0}, initial) == MatterError2D::None);
    MixtureCell2D wall; wall.solid = true;
    const std::array<TileMixtureEdit2D, 1> edits{{
        {{{0, 0}, 0, 2}, initial, wall}
    }};
    const auto before = captureTileMixtureToken2D(journal, matter);
    const auto rejected = applyTileMixtureEdits2D(journal, matter, before, edits);
    CHECK_FALSE(rejected.committed);
    CHECK(rejected.status == TileMixtureStatus2D::Conservation);
    CHECK(journal.token() == before.tile && matter.checksum() == before.matterChecksum);
    const auto accepted = applyTileMixtureEdits2D(journal, matter, before, edits,
        TileMixtureExchange2D::ExplicitSourceSink);
    CHECK(accepted.committed);
    CHECK(accepted.gasDelta[1] == -9);
    CHECK(accepted.heatDelta == -30);
    CHECK(map.getTile(TileCoord{0, 0}) == 2 && matter.cell({0, 0})->solid);
}

TEST_CASE(stale_matter_and_invalid_cells_never_publish_tiles) {
    Tilemap map; map.cols = map.rows = 2;
    TileEditJournal2D journal(map);
    MatterMixture2D matter;
    const std::array<std::uint32_t, 1> species{7};
    CHECK(matter.initialize(2, 2, species) == MatterError2D::None);
    const auto before = captureTileMixtureToken2D(journal, matter);
    MixtureCell2D changed; changed.gas[0] = 1;
    CHECK(matter.setCell({1, 0}, changed) == MatterError2D::None);
    const std::array<TileMixtureEdit2D, 1> edit{{
        {{{0, 0}, 0, 1}, {}, {}}
    }};
    const auto stale = applyTileMixtureEdits2D(journal, matter, before, edit);
    CHECK_FALSE(stale.committed);
    CHECK(stale.status == TileMixtureStatus2D::StaleMatter);
    CHECK(map.getTile(TileCoord{0, 0}) == 0);
    auto invalid = edit;
    invalid[0].replacementMatter.solid = true;
    invalid[0].replacementMatter.gas[0] = 1;
    const auto current = captureTileMixtureToken2D(journal, matter);
    const auto failed = applyTileMixtureEdits2D(journal, matter, current, invalid);
    CHECK_FALSE(failed.committed);
    CHECK(failed.status == TileMixtureStatus2D::Invalid);
    CHECK(journal.token() == current.tile && map.getTile(TileCoord{0, 0}) == 0);
}

TEST_SUITE_END

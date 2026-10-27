#include "AY2D/TileOverlayCheckpoint2D.h"
#include "AYTest.h"

#include <vector>

using namespace ayt::ay2d;

namespace {
void configure(Tilemap& map) {
    map.cols = 65; map.rows = 65;
    map.tileWidth = map.tileHeight = 16;
    map.defaultTileId = 2;
    map.cellOrigin = {4.0f, -8.0f};
    map.tileCollisionFlags[3] = CollisionFlags::Solid;
    map.setTile(TileCoord{0, 0}, 3);
}
}

TEST_SUITE(TileOverlayCheckpoint2DSuite)

    TEST_CASE(RoundTripAndFullConsumerRefresh) {
        Tilemap authored, live, restored;
        configure(authored); configure(live); configure(restored);
        TileEditJournal2D edits(live), restoreJournal(restored);
        CHECK(edits.apply(edits.token(), {{{1, 2}, 2, 4}, {{64, 64}, 2, 5}})
            == TileEditStatus2D::Ok);
        std::vector<std::uint8_t> bytes;
        CHECK(encodeTileOverlayCheckpoint2D(authored, live, bytes)
            == TileOverlayCheckpointStatus2D::Ok);
        CHECK(bytes.size() == 28 + 2 * 8 + 8);
        const auto before = restoreJournal.token();
        CHECK(restoreTileOverlayCheckpoint2D(bytes, authored, restoreJournal)
            == TileOverlayCheckpointStatus2D::Ok);
        CHECK(restored.getTile(TileCoord{1, 2}) == 4);
        CHECK(restored.getTile(TileCoord{64, 64}) == 5);
        CHECK(restored.getTile(TileCoord{0, 0}) == 3);
        CHECK(restoreJournal.changesSince(before).status
            == TileEditStatus2D::FullRefresh);
        CHECK(restoreJournal.apply(restoreJournal.token(),
            {{{1, 2}, 4, 6}}) == TileEditStatus2D::Ok);
    }

    TEST_CASE(RejectChangedBaseAndCorruptBytesWithoutPublication) {
        Tilemap authored, live, target;
        configure(authored); configure(live); configure(target);
        TileEditJournal2D edits(live), targetJournal(target);
        CHECK(edits.apply(edits.token(), {{{1, 2}, 2, 4}})
            == TileEditStatus2D::Ok);
        std::vector<std::uint8_t> bytes;
        CHECK(encodeTileOverlayCheckpoint2D(authored, live, bytes)
            == TileOverlayCheckpointStatus2D::Ok);
        auto oldToken = targetJournal.token();
        auto corrupt = bytes;
        corrupt[28] ^= 1;
        CHECK(restoreTileOverlayCheckpoint2D(corrupt, authored, targetJournal)
            == TileOverlayCheckpointStatus2D::InvalidBytes);
        CHECK(targetJournal.token() == oldToken);
        CHECK(target.getTile(TileCoord{1, 2}) == 2);
        authored.setTile(TileCoord{2, 2}, 7);
        CHECK(restoreTileOverlayCheckpoint2D(bytes, authored, targetJournal)
            == TileOverlayCheckpointStatus2D::BaseMismatch);
        CHECK(targetJournal.token() == oldToken);
        CHECK(target.getTile(TileCoord{1, 2}) == 2);
        authored.setTile(TileCoord{2, 2}, 2);
        target.tileCollisionFlags[3] = CollisionFlags::Empty;
        CHECK(restoreTileOverlayCheckpoint2D(bytes, authored, targetJournal)
            == TileOverlayCheckpointStatus2D::InvalidState);
        CHECK(targetJournal.token() == oldToken);
    }

    TEST_CASE(RejectNonFreshTargetAndCapacityWithoutChangingOutput) {
        Tilemap authored, live, target;
        configure(authored); configure(live); configure(target);
        TileEditJournal2D targetJournal(target);
        CHECK(targetJournal.apply(targetJournal.token(), {{{1, 2}, 2, 9}})
            == TileEditStatus2D::Ok);
        std::vector<std::uint8_t> emptyOverlay;
        CHECK(encodeTileOverlayCheckpoint2D(authored, authored, emptyOverlay)
            == TileOverlayCheckpointStatus2D::Ok);
        const auto before = targetJournal.token();
        CHECK(restoreTileOverlayCheckpoint2D(emptyOverlay, target, targetJournal)
            == TileOverlayCheckpointStatus2D::InvalidState);
        CHECK(restoreTileOverlayCheckpoint2D(emptyOverlay, authored, targetJournal)
            == TileOverlayCheckpointStatus2D::BaseMismatch);
        CHECK(targetJournal.token() == before);
        CHECK(target.getTile(TileCoord{1, 2}) == 9);

        TileEditJournal2D liveJournal(live);
        std::vector<TileEdit2D> batch;
        batch.reserve(TileEditJournal2D::kMaxEdits);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x)
                batch.push_back({{x, y}, authored.getTile(TileCoord{x, y}), 8});
        CHECK(liveJournal.apply(liveJournal.token(), batch)
            == TileEditStatus2D::Ok);
        CHECK(liveJournal.apply(liveJournal.token(), {{{64, 64}, 2, 8}})
            == TileEditStatus2D::Ok);
        std::vector<std::uint8_t> output{42};
        CHECK(encodeTileOverlayCheckpoint2D(authored, live, output)
            == TileOverlayCheckpointStatus2D::Capacity);
        CHECK(output.size() == 1 && output[0] == 42);
    }

    TEST_CASE(WideTileIdsRoundTrip) {
        Tilemap authored, live, target;
        for (auto* map : {&authored, &live, &target}) {
            map->cols = 2; map->rows = 1;
            map->tileWidth = map->tileHeight = 8;
            map->mode = TileIdPackMode::Wide32;
            map->defaultTileId = 0x10001u;
        }
        TileEditJournal2D liveJournal(live), targetJournal(target);
        CHECK(liveJournal.apply(liveJournal.token(),
            {{{1, 0}, 0x10001u, 0x12345678u}}) == TileEditStatus2D::Ok);
        std::vector<std::uint8_t> bytes;
        CHECK(encodeTileOverlayCheckpoint2D(authored, live, bytes)
            == TileOverlayCheckpointStatus2D::Ok);
        CHECK(restoreTileOverlayCheckpoint2D(bytes, authored, targetJournal)
            == TileOverlayCheckpointStatus2D::Ok);
        CHECK(target.getTile(TileCoord{1, 0}) == 0x12345678u);
    }

TEST_SUITE_END

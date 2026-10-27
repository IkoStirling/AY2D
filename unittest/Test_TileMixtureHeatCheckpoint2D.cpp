#include "AY2D/TileMixtureHeatCheckpoint2D.h"
#include "AYTest.h"

#include <array>

using namespace ayt::ay2d;

namespace {
void mapSetup(Tilemap& map) {
    map.cols = 2; map.rows = 1;
    map.tileWidth = map.tileHeight = 16;
    map.defaultTileId = 1;
}
void sample(MatterMixture2D& matter, FacilityNetwork2D& facility,
    MixtureFacilityLayout2D& layout, MixtureFacilityHeatLedger2D& heat) {
    const std::array<std::uint32_t, 1> species{11};
    CHECK(matter.initialize(2, 1, species) == MatterError2D::None);
    CHECK(facility.initialize(2, 1) == FacilityError2D::None);
    FacilityNode2D source;
    source.id = 10; source.cell = {0, 0}; source.resource = 11;
    source.ports = 2; source.storageCapacity = 5; source.stored = 5;
    FacilityNode2D sink;
    sink.id = 20; sink.cell = {1, 0}; sink.resource = 11;
    sink.ports = 8;
    CHECK(facility.upsert(source) == FacilityError2D::None);
    CHECK(facility.upsert(sink) == FacilityError2D::None);
    layout.directed = true;
    layout.ports = {
        {10, {0, 0}, 11, MatterFacilityChannel2D::Gas,
            MatterFacilityDirection2D::Intake, 0},
        {20, {1, 0}, 11, MatterFacilityChannel2D::Gas,
            MatterFacilityDirection2D::Outlet, 5}};
    layout.edges = {{10, 20, 5}};
    heat.tick = 0;
    heat.entries = {{10, 20}};
}
void reseal(std::vector<std::uint8_t>& bytes) {
    std::uint64_t hash = 14695981039346656037ull;
    for (std::size_t i = 0; i < bytes.size() - 8; ++i)
        hash = (hash ^ bytes[i]) * 1099511628211ull;
    for (unsigned i = 0; i < 8; ++i)
        bytes[bytes.size() - 8 + i] = std::uint8_t(hash >> (8 * i));
}
}

TEST_SUITE(TileMixtureHeatCheckpoint2DSuite)

TEST_CASE(JointRestorePublishesTerrainMatterFacilityAndHeat) {
    Tilemap authored, live, target;
    mapSetup(authored); mapSetup(live); mapSetup(target);
    TileEditJournal2D liveJournal(live), targetJournal(target);
    CHECK(liveJournal.apply(liveJournal.token(), {{{1, 0}, 1, 5}})
        == TileEditStatus2D::Ok);
    MatterMixture2D matter, loadedMatter;
    FacilityNetwork2D facility, loadedFacility;
    MixtureFacilityLayout2D layout, loadedLayout;
    MixtureFacilityHeatLedger2D heat, loadedHeat;
    sample(matter, facility, layout, heat);
    std::vector<std::uint8_t> bytes;
    CHECK(encodeTileMixtureHeatCheckpoint2D(authored, live, matter,
        facility, layout, heat, bytes) == TileMixtureHeatCheckpointStatus2D::Ok);
    const auto token = targetJournal.token();
    CHECK(restoreTileMixtureHeatCheckpoint2D(bytes, authored, targetJournal,
        loadedMatter, loadedFacility, loadedLayout, loadedHeat)
        == TileMixtureHeatCheckpointStatus2D::Ok);
    CHECK(target.getTile(TileCoord{1, 0}) == 5);
    CHECK(targetJournal.changesSince(token).status == TileEditStatus2D::FullRefresh);
    CHECK(loadedMatter.checksum() == matter.checksum());
    CHECK(loadedFacility.checksum() == facility.checksum());
    CHECK(loadedLayout.directed && loadedLayout.edges.size() == 1);
    CHECK(loadedHeat == heat);
}

TEST_CASE(BadNestedHeatOrChangedAuthorPreservesEveryOwner) {
    Tilemap authored, live, target;
    mapSetup(authored); mapSetup(live); mapSetup(target);
    TileEditJournal2D liveJournal(live), targetJournal(target);
    CHECK(liveJournal.apply(liveJournal.token(), {{{1, 0}, 1, 5}})
        == TileEditStatus2D::Ok);
    MatterMixture2D matter, loadedMatter;
    FacilityNetwork2D facility, loadedFacility;
    MixtureFacilityLayout2D layout, loadedLayout;
    MixtureFacilityHeatLedger2D heat, loadedHeat;
    sample(matter, facility, layout, heat);
    std::vector<std::uint8_t> bytes;
    CHECK(encodeTileMixtureHeatCheckpoint2D(authored, live, matter,
        facility, layout, heat, bytes) == TileMixtureHeatCheckpointStatus2D::Ok);
    const auto token = targetJournal.token();
    auto corrupt = bytes;
    corrupt[corrupt.size() - 9] ^= 1;
    reseal(corrupt);
    CHECK(restoreTileMixtureHeatCheckpoint2D(corrupt, authored, targetJournal,
        loadedMatter, loadedFacility, loadedLayout, loadedHeat)
        == TileMixtureHeatCheckpointStatus2D::InvalidBytes);
    CHECK(targetJournal.token() == token);
    CHECK(target.getTile(TileCoord{1, 0}) == 1);
    CHECK(loadedMatter.cols() == 0 && loadedFacility.tick() == 0);
    CHECK(loadedLayout.edges.empty() && loadedHeat.entries.empty());

    authored.setTile(TileCoord{0, 0}, 9);
    CHECK(restoreTileMixtureHeatCheckpoint2D(bytes, authored, targetJournal,
        loadedMatter, loadedFacility, loadedLayout, loadedHeat)
        == TileMixtureHeatCheckpointStatus2D::BaseMismatch);
    CHECK(targetJournal.token() == token);
    CHECK(loadedMatter.cols() == 0 && loadedLayout.edges.empty());
}

TEST_SUITE_END

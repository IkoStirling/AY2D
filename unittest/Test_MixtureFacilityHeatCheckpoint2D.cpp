#include "AY2D/MixtureFacilityHeatCheckpoint2D.h"
#include "AYTest.h"

#include <array>

using namespace ayt::ay2d;

TEST_SUITE(MixtureFacilityHeatCheckpoint2DSuite)

TEST_CASE(joint_checkpoint_restores_inventory_heat_ports_and_owners)
{
    MatterMixture2D matter;
    FacilityNetwork2D facility;
    const std::array<std::uint32_t, 1> species{11};
    CHECK(matter.initialize(2, 1, species) == MatterError2D::None);
    CHECK(facility.initialize(2, 1) == FacilityError2D::None);
    MixtureCell2D source;
    source.gas[0] = 30;
    source.heat = 100;
    CHECK(matter.setCell({0, 0}, source) == MatterError2D::None);
    FacilityNode2D intake;
    intake.id = 10; intake.cell = {0, 0}; intake.resource = 11;
    intake.ports = 2; intake.storageCapacity = 20;
    FacilityNode2D outlet;
    outlet.id = 20; outlet.cell = {1, 0}; outlet.resource = 11;
    outlet.ports = 8;
    CHECK(facility.upsert(intake) == FacilityError2D::None);
    CHECK(facility.upsert(outlet) == FacilityError2D::None);
    MixtureFacilityLayout2D layout;
    layout.ports = {
        {10, {0, 0}, 11, MatterFacilityChannel2D::Gas,
            MatterFacilityDirection2D::Intake, 10},
        {20, {1, 0}, 11, MatterFacilityChannel2D::Gas,
            MatterFacilityDirection2D::Outlet, 0}};
    MixtureFacilityHeatLedger2D heat;
    const std::array<MixtureMembrane2D, 1> barrier{{
        {{0, 0}, {1, 0}, 0, 0, 0, 0, 0}}};
    MixtureFacilityOptions2D options;
    options.membranes = barrier;
    options.heatPerUnit = 3;
    CHECK(exchangeMixtureFacilityWithHeat2D(
        matter, facility, heat, 1, layout.ports, options).error ==
          MatterFacilityError2D::None);
    CHECK(heat.entries.size() == 1 && heat.entries[0].heat == 30);

    std::vector<std::uint8_t> bytes;
    CHECK(encodeMixtureFacilityHeatCheckpoint2D(
        matter, facility, layout, heat, bytes) ==
          MixtureFacilityCheckpointStatus2D::None);
    CHECK(bytes.size() > 24);
    MatterMixture2D restoredMatter;
    FacilityNetwork2D restoredFacility;
    MixtureFacilityLayout2D restoredLayout;
    MixtureFacilityHeatLedger2D restoredHeat;
    CHECK(restoreMixtureFacilityHeatCheckpoint2D(bytes,
        restoredMatter, restoredFacility, restoredLayout, restoredHeat) ==
          MixtureFacilityCheckpointStatus2D::None);
    CHECK(restoredMatter.checksum() == matter.checksum());
    CHECK(restoredFacility.checksum() == facility.checksum());
    CHECK(restoredLayout.ports.size() == 2 &&
          restoredLayout.ports[0].nodeId == 10);
    CHECK(restoredHeat == heat);
    const auto savedMatter = restoredMatter.checksum();
    const auto savedFacility = restoredFacility.checksum();

    auto replayMatter = restoredMatter;
    auto replayFacility = restoredFacility;
    auto replayHeat = restoredHeat;
    auto replayPorts = restoredLayout.ports;
    replayPorts[0].maxPerTick = 0;
    replayPorts[1].maxPerTick = 20;
    options.heatPerUnit = 0;
    CHECK(exchangeMixtureFacilityWithHeat2D(replayMatter, replayFacility,
        replayHeat, 2, replayPorts, options).error ==
          MatterFacilityError2D::None);
    CHECK(replayHeat.entries.empty());
    CHECK(replayMatter.cell({1, 0})->heat == 30);

    bytes[bytes.size() - 9] ^= 1;
    CHECK(restoreMixtureFacilityHeatCheckpoint2D(bytes,
        restoredMatter, restoredFacility, restoredLayout, restoredHeat) ==
          MixtureFacilityCheckpointStatus2D::InvalidBytes);
    CHECK(restoredMatter.checksum() == savedMatter);
    CHECK(restoredFacility.checksum() == savedFacility);
    CHECK(restoredHeat == heat);
    bytes[bytes.size() - 9] ^= 1;

    auto invalid = heat;
    invalid.entries[0].heat = 21'000'000;
    const auto oldBytes = bytes;
    CHECK(encodeMixtureFacilityHeatCheckpoint2D(
        matter, facility, layout, invalid, bytes) ==
          MixtureFacilityCheckpointStatus2D::InvalidState);
    CHECK(bytes == oldBytes);
    invalid = heat;
    invalid.tick = 0;
    CHECK(encodeMixtureFacilityHeatCheckpoint2D(
        matter, facility, layout, invalid, bytes) ==
          MixtureFacilityCheckpointStatus2D::InvalidState);
}

TEST_CASE(directed_checkpoint_restores_valve_and_stored_heat_for_next_tick)
{
    MatterMixture2D matter;
    FacilityNetwork2D facility;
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
    MixtureFacilityLayout2D layout;
    layout.directed = true;
    layout.ports = {
        {10, {0, 0}, 11, MatterFacilityChannel2D::Gas,
            MatterFacilityDirection2D::Intake, 0},
        {20, {1, 0}, 11, MatterFacilityChannel2D::Gas,
            MatterFacilityDirection2D::Outlet, 5}};
    layout.edges = {{10, 20, 5}};
    MixtureFacilityHeatLedger2D heat{0, {{10, 20}}};
    std::vector<std::uint8_t> bytes;
    CHECK(encodeMixtureFacilityHeatCheckpoint2D(
        matter, facility, layout, heat, bytes) ==
          MixtureFacilityCheckpointStatus2D::None);
    MatterMixture2D loadedMatter;
    FacilityNetwork2D loadedFacility;
    MixtureFacilityLayout2D loadedLayout;
    MixtureFacilityHeatLedger2D loadedHeat;
    CHECK(restoreMixtureFacilityHeatCheckpoint2D(bytes,
        loadedMatter, loadedFacility, loadedLayout, loadedHeat) ==
          MixtureFacilityCheckpointStatus2D::None);
    CHECK(loadedLayout.directed && loadedLayout.edges.size() == 1);
    MixtureFacilityOptions2D options;
    options.directed = loadedLayout.directed;
    options.edges = loadedLayout.edges;
    CHECK(exchangeMixtureFacilityWithHeat2D(loadedMatter, loadedFacility,
        loadedHeat, 1, loadedLayout.ports, options).error ==
          MatterFacilityError2D::None);
    CHECK(loadedHeat.entries.empty());
    CHECK(loadedMatter.cell({1, 0})->heat == 20);
    CHECK(loadedMatter.cell({1, 0})->gas[0] == 5);
}

TEST_SUITE_END

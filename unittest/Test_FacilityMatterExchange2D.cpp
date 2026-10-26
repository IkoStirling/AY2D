#include "AY2D/FacilityMatterExchange2D.h"
#include "AYTest.h"

#include <array>

using namespace ayt::ay2d;

namespace {
FacilityNode2D conduit(std::uint64_t id, std::int32_t x,
    std::uint8_t ports) {
    FacilityNode2D node;
    node.id = id; node.cell = {x, 0};
    node.resource = 1; node.ports = ports;
    return node;
}
std::array<MatterFacilityPort2D, 2> endpoints(
    std::uint32_t intake, std::uint32_t outlet) {
    return {{{10, {0, 0}, MatterFacilityChannel2D::Gas,
                 MatterFacilityDirection2D::Intake, intake},
             {20, {1, 0}, MatterFacilityChannel2D::Gas,
                 MatterFacilityDirection2D::Outlet, outlet}}};
}
}

TEST_SUITE(FacilityMatterExchange2DSuite)

TEST_CASE(PumpMovesRealGasAndRejectsSpillAtomically) {
    MatterGrid2D matter;
    FacilityNetwork2D facility;
    CHECK(matter.initialize(2, 1) == MatterError2D::None);
    CHECK(facility.initialize(2, 1) == FacilityError2D::None);
    CHECK(matter.setCell({0, 0}, {100, 0, 0, false})
        == MatterError2D::None);
    CHECK(facility.upsert(conduit(10, 0, 2)) == FacilityError2D::None);
    CHECK(facility.upsert(conduit(20, 1, 8)) == FacilityError2D::None);
    const auto matterBefore = matter.checksum();
    const auto facilityBefore = facility.checksum();
    const auto tooSmall = endpoints(20, 10);
    const auto failed = exchangeMatterFacility2D(matter, facility, 1,
        tooSmall);
    CHECK(failed.error == MatterFacilityError2D::Imbalanced);
    CHECK(failed.facility.spilled == 10);
    CHECK(matter.checksum() == matterBefore);
    CHECK(facility.checksum() == facilityBefore);
    CHECK(matter.tick() == 0 && facility.tick() == 0);

    const auto balanced = endpoints(20, 20);
    const auto success = exchangeMatterFacility2D(matter, facility, 1,
        balanced);
    CHECK(success.error == MatterFacilityError2D::None);
    CHECK(success.intake == 20 && success.outlet == 20);
    CHECK(success.matter.gasMoved == 12);
    CHECK(matter.cell({0, 0})->gas == 68);
    CHECK(matter.cell({1, 0})->gas == 32);
    CHECK(facility.node(10)->production == 0);
    CHECK(facility.node(20)->demand == 0);
    CHECK(success.dirtyChunks.size() == 1);
    CHECK(matter.tick() == 1 && facility.tick() == 1);
    CHECK(exchangeMatterFacility2D(matter, facility, 1,
        balanced).error == MatterFacilityError2D::InvalidTick);
    MatterGrid2D restoredMatter;
    FacilityNetwork2D restoredFacility;
    CHECK(restoredMatter.restore(matter.snapshot()) == MatterError2D::None);
    CHECK(restoredFacility.restore(facility.snapshot()) == FacilityError2D::None);
    CHECK(exchangeMatterFacility2D(matter, facility, 2,
        balanced).error == MatterFacilityError2D::None);
    CHECK(exchangeMatterFacility2D(restoredMatter, restoredFacility, 2,
        balanced).error == MatterFacilityError2D::None);
    CHECK(restoredMatter.checksum() == matter.checksum());
    CHECK(restoredFacility.checksum() == facility.checksum());
}

TEST_CASE(DirectedValveAndPhaseRuleUseOneCommitBoundary) {
    MatterGrid2D matter;
    FacilityNetwork2D facility;
    CHECK(matter.initialize(2, 1) == MatterError2D::None);
    CHECK(facility.initialize(2, 1) == FacilityError2D::None);
    CHECK(matter.setCell({0, 0}, {0, 10, 100, false})
        == MatterError2D::None);
    CHECK(facility.upsert(conduit(10, 0, 2)) == FacilityError2D::None);
    CHECK(facility.upsert(conduit(20, 1, 8)) == FacilityError2D::None);
    const MatterPhaseRule2D phase{-20, 20, 5, 4};
    const auto ports = endpoints(4, 4);
    const std::array reverse{FacilityTransportEdge2D{20, 10, 4}};
    MatterFacilityOptions2D options;
    options.directed = true;
    options.edges = reverse;
    options.phase = &phase;
    const auto oldMatter = matter.checksum();
    const auto oldFacility = facility.checksum();
    CHECK(exchangeMatterFacility2D(matter, facility, 1, ports,
        options).error == MatterFacilityError2D::Imbalanced);
    CHECK(matter.checksum() == oldMatter);
    CHECK(facility.checksum() == oldFacility);
    const std::array forward{FacilityTransportEdge2D{10, 20, 4}};
    options.edges = forward;
    const auto result = exchangeMatterFacility2D(matter, facility, 1,
        ports, options);
    CHECK(result.error == MatterFacilityError2D::None);
    CHECK(result.matter.evaporated == 4);
    CHECK(result.intake == 4 && result.outlet == 4);
    CHECK(matter.cell({0, 0})->gas == 0);
    CHECK(matter.cell({1, 0})->gas == 4);
    CHECK(matter.cell({0, 0})->liquid == 5);
    CHECK(matter.cell({1, 0})->liquid == 1);
    CHECK(matter.cell({0, 0})->heat == 68);
    CHECK(matter.cell({1, 0})->heat == 12);
    CHECK(matter.cell({0, 0})->gas + matter.cell({0, 0})->liquid
        + matter.cell({1, 0})->gas + matter.cell({1, 0})->liquid == 10);
    CHECK(matter.cell({0, 0})->heat + matter.cell({1, 0})->heat
        + 5 * static_cast<std::int64_t>(matter.cell({1, 0})->gas) == 100);
}

TEST_CASE(InvalidEndpointCannotMutateEitherOwner) {
    MatterGrid2D matter;
    FacilityNetwork2D facility;
    CHECK(matter.initialize(2, 1) == MatterError2D::None);
    CHECK(facility.initialize(2, 1) == FacilityError2D::None);
    CHECK(facility.upsert(conduit(10, 0, 2)) == FacilityError2D::None);
    CHECK(facility.upsert(conduit(20, 1, 8)) == FacilityError2D::None);
    const auto before = matter.checksum();
    auto ports = endpoints(4, 4);
    ports[1].cell = ports[0].cell;
    CHECK(exchangeMatterFacility2D(matter, facility, 1,
        ports).error == MatterFacilityError2D::Invalid);
    CHECK(matter.checksum() == before);
    CHECK(matter.tick() == 0 && facility.tick() == 0);
}

TEST_CASE(PumpCarriesAuthoredHeatWithoutCreatingEnergy) {
    MatterGrid2D matter;
    FacilityNetwork2D facility;
    CHECK(matter.initialize(2, 1) == MatterError2D::None);
    CHECK(facility.initialize(2, 1) == FacilityError2D::None);
    CHECK(matter.setCell({0, 0}, {100, 0, 400, false})
        == MatterError2D::None);
    CHECK(facility.upsert(conduit(10, 0, 2)) == FacilityError2D::None);
    CHECK(facility.upsert(conduit(20, 1, 8)) == FacilityError2D::None);
    MatterFacilityOptions2D options;
    options.heatPerUnit = 3;
    const auto ports = endpoints(20, 20);
    const auto result = exchangeMatterFacility2D(matter, facility, 1,
        ports, options);
    CHECK(result.error == MatterFacilityError2D::None);
    CHECK(result.intake == 20 && result.outlet == 20
        && result.conduitHeatMoved == 60);
    CHECK(matter.cell({0, 0})->heat == 290
        && matter.cell({1, 0})->heat == 110);
    CHECK(matter.cell({0, 0})->heat + matter.cell({1, 0})->heat == 400);
    CHECK(matter.cell({0, 0})->gas + matter.cell({1, 0})->gas == 100);
}

TEST_CASE(PumpCanCarrySignedCoolingEnergy) {
    MatterGrid2D matter;
    FacilityNetwork2D facility;
    CHECK(matter.initialize(2, 1) == MatterError2D::None);
    CHECK(facility.initialize(2, 1) == FacilityError2D::None);
    CHECK(matter.setCell({0, 0}, {100, 0, 400, false})
        == MatterError2D::None);
    CHECK(facility.upsert(conduit(10, 0, 2)) == FacilityError2D::None);
    CHECK(facility.upsert(conduit(20, 1, 8)) == FacilityError2D::None);
    MatterFacilityOptions2D options;
    options.heatPerUnit = -3;
    const auto result = exchangeMatterFacility2D(matter, facility, 1,
        endpoints(20, 20), options);
    CHECK(result.error == MatterFacilityError2D::None
        && result.conduitHeatMoved == 60);
    CHECK(matter.cell({0, 0})->heat == 410
        && matter.cell({1, 0})->heat == -10);
    CHECK(matter.cell({0, 0})->heat + matter.cell({1, 0})->heat == 400);
}

TEST_CASE(PumpRejectsHeatBoundsBeforeEitherOwnerAdvances) {
    MatterGrid2D matter;
    FacilityNetwork2D facility;
    CHECK(matter.initialize(2, 1) == MatterError2D::None);
    CHECK(facility.initialize(2, 1) == FacilityError2D::None);
    CHECK(matter.setCell({0, 0}, {100, 0, -MatterGrid2D::kMaxHeat, false})
        == MatterError2D::None);
    CHECK(matter.setCell({1, 0}, {0, 0, -MatterGrid2D::kMaxHeat, false})
        == MatterError2D::None);
    CHECK(facility.upsert(conduit(10, 0, 2)) == FacilityError2D::None);
    CHECK(facility.upsert(conduit(20, 1, 8)) == FacilityError2D::None);
    const auto beforeMatter = matter.checksum();
    const auto beforeFacility = facility.checksum();
    MatterFacilityOptions2D options;
    options.heatPerUnit = 1'000'001;
    const auto ports = endpoints(20, 20);
    CHECK(exchangeMatterFacility2D(matter, facility, 1, ports,
        options).error == MatterFacilityError2D::Invalid);
    options.heatPerUnit = 3;
    CHECK(exchangeMatterFacility2D(matter, facility, 1, ports,
        options).error == MatterFacilityError2D::Matter);
    CHECK(matter.checksum() == beforeMatter
        && facility.checksum() == beforeFacility);
    CHECK(matter.tick() == 0 && facility.tick() == 0);
}

TEST_SUITE_END

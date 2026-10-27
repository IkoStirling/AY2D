#include "AY2D/MixtureFacilityExchange2D.h"
#include "AYTest.h"

#include <array>

using namespace ayt::ay2d;

namespace {
void setupHeatBus(MatterMixture2D& matter, FacilityNetwork2D& facility) {
    const std::array<std::uint32_t, 1> species{11};
    CHECK(matter.initialize(2, 1, species) == MatterError2D::None);
    CHECK(facility.initialize(2, 1) == FacilityError2D::None);
    MixtureCell2D source;
    source.gas[0] = 40;
    source.heat = 200;
    CHECK(matter.setCell({0, 0}, source) == MatterError2D::None);
    FacilityNode2D inlet;
    inlet.id = 10; inlet.cell = {0, 0}; inlet.resource = 11;
    inlet.ports = 2; inlet.storageCapacity = 20;
    FacilityNode2D outlet;
    outlet.id = 20; outlet.cell = {1, 0}; outlet.resource = 11;
    outlet.ports = 8;
    CHECK(facility.upsert(inlet) == FacilityError2D::None);
    CHECK(facility.upsert(outlet) == FacilityError2D::None);
}
std::array<MixtureFacilityPort2D, 2> pump(std::uint32_t intake,
                                            std::uint32_t outlet) {
    return {{{10, {0, 0}, 11, MatterFacilityChannel2D::Gas,
                 MatterFacilityDirection2D::Intake, intake},
             {20, {1, 0}, 11, MatterFacilityChannel2D::Gas,
                 MatterFacilityDirection2D::Outlet, outlet}}};
}
MixtureFacilityOptions2D blocked(std::int64_t heatPerUnit) {
    // The static lifetime keeps this borrowed span valid for the call.
    static constexpr std::array<MixtureMembrane2D, 1> barrier{{
        {{0, 0}, {1, 0}, 0, 0, 0, 0, 0}}};
    MixtureFacilityOptions2D options;
    options.membranes = barrier;
    options.heatPerUnit = heatPerUnit;
    return options;
}
}

TEST_SUITE(MixtureFacilityHeat2DSuite)

TEST_CASE(buffered_heat_survives_changed_intake_temperature_and_drains)
{
    MatterMixture2D matter;
    FacilityNetwork2D facility;
    setupHeatBus(matter, facility);
    MixtureFacilityHeatLedger2D heat;
    const auto firstPorts = pump(20, 0);
    const auto first = exchangeMixtureFacilityWithHeat2D(
        matter, facility, heat, 1, firstPorts, blocked(3));
    CHECK(first.error == MatterFacilityError2D::None);
    CHECK(first.storedHeatBefore == 0 && first.storedHeatAfter == 60);
    CHECK(heat.tick == 1 && heat.entries.size() == 1);
    CHECK(heat.entries[0].nodeId == 10 && heat.entries[0].heat == 60);
    CHECK(facility.node(10)->stored == 20);
    CHECK(matter.cell({0, 0})->heat == 140);

    const auto secondPorts = pump(10, 15);
    const auto second = exchangeMixtureFacilityWithHeat2D(
        matter, facility, heat, 2, secondPorts, blocked(5));
    CHECK(second.error == MatterFacilityError2D::None);
    CHECK(second.storedHeatBefore == 60 && second.storedHeatAfter == 55);
    CHECK(heat.entries.size() == 1 && heat.entries[0].heat == 55);
    CHECK(facility.node(10)->stored == 15);
    CHECK(matter.cell({0, 0})->heat == 90);
    CHECK(matter.cell({1, 0})->heat == 55);

    const auto thirdPorts = pump(0, 15);
    const auto third = exchangeMixtureFacilityWithHeat2D(
        matter, facility, heat, 3, thirdPorts, blocked(0));
    CHECK(third.error == MatterFacilityError2D::None);
    CHECK(third.storedHeatBefore == 55 && third.storedHeatAfter == 0);
    CHECK(heat.tick == 3 && heat.entries.empty());
    CHECK(facility.node(10)->stored == 0);
    CHECK(matter.cell({1, 0})->heat == 110);
    CHECK(matter.cell({0, 0})->heat + matter.cell({1, 0})->heat == 200);
}

TEST_CASE(invalid_ledger_directed_route_and_heat_overflow_roll_back)
{
    MatterMixture2D matter;
    FacilityNetwork2D facility;
    setupHeatBus(matter, facility);
    MixtureFacilityHeatLedger2D heat;
    auto options = blocked(3);
    const auto p = pump(20, 0);
    const auto oldMatter = matter.checksum();
    const auto oldFacility = facility.checksum();
    heat.tick = 1;
    CHECK(exchangeMixtureFacilityWithHeat2D(
        matter, facility, heat, 1, p, options).error ==
          MatterFacilityError2D::InvalidTick);
    heat.tick = 0;
    heat.entries.push_back({10, 1});
    CHECK(exchangeMixtureFacilityWithHeat2D(
        matter, facility, heat, 1, p, options).error ==
          MatterFacilityError2D::Invalid);
    heat.entries.clear();
    options.directed = true;
    CHECK(exchangeMixtureFacilityWithHeat2D(
        matter, facility, heat, 1, p, options).error ==
          MatterFacilityError2D::Invalid);
    CHECK(matter.checksum() == oldMatter);
    CHECK(facility.checksum() == oldFacility);
    CHECK(heat.tick == 0 && heat.entries.empty());

    auto cell = *matter.cell({0, 0});
    cell.heat = -MatterGrid2D::kMaxHeat;
    CHECK(matter.setCell({0, 0}, cell) == MatterError2D::None);
    const auto lowHeatMatter = matter.checksum();
    CHECK(exchangeMixtureFacilityWithHeat2D(
        matter, facility, heat, 1, p, blocked(3)).error ==
          MatterFacilityError2D::Matter);
    CHECK(matter.checksum() == lowHeatMatter);
    CHECK(facility.checksum() == oldFacility);
    CHECK(heat.tick == 0 && heat.entries.empty());
}

TEST_SUITE_END

#include "AY2D/ControlledFacilityExchange2D.h"
#include "AYTest.h"

#include <array>

using namespace ayt::ay2d;

namespace {
void setup(FacilityLogicNetwork2D& logic, FacilityNetwork2D& facility) {
    CHECK(logic.initialize(2, 1) == FacilityLogicError2D::None);
    CHECK(facility.initialize(2, 1) == FacilityError2D::None);
    FacilityLogicNode2D switchNode;
    switchNode.id = 1; switchNode.cell = {0, 0};
    switchNode.gate = FacilityLogicGate2D::Source;
    switchNode.outputPorts = 2;
    CHECK(logic.upsert(switchNode) == FacilityLogicError2D::None);
    FacilityNode2D inlet;
    inlet.id = 10; inlet.cell = {0, 0};
    inlet.resource = 1; inlet.ports = 2;
    FacilityNode2D outlet = inlet;
    outlet.id = 20; outlet.cell = {1, 0}; outlet.ports = 8;
    CHECK(facility.upsert(inlet) == FacilityError2D::None);
    CHECK(facility.upsert(outlet) == FacilityError2D::None);
}
constexpr std::array<MatterFacilityPort2D, 2> kPorts{{
    {10, {0, 0}, MatterFacilityChannel2D::Gas,
        MatterFacilityDirection2D::Intake, 20},
    {20, {1, 0}, MatterFacilityChannel2D::Gas,
        MatterFacilityDirection2D::Outlet, 20}}};
constexpr std::array<FacilityTransportEdge2D, 1> kEdge{{{10, 20, 20}}};
constexpr std::array<FacilityControlBinding2D, 2> kBoth{{
    {1, FacilityControlTarget2D::Port, 10, 0, true},
    {1, FacilityControlTarget2D::DirectedEdge, 10, 20, true}}};
}

TEST_SUITE(ControlledFacilityExchange2DSuite)

TEST_CASE(ClosedPumpAdvancesNaturalMatterThenOpensOnSignal) {
    FacilityLogicNetwork2D logic; FacilityNetwork2D facility;
    MatterGrid2D matter;
    setup(logic, facility);
    CHECK(matter.initialize(2, 1) == MatterError2D::None);
    CHECK(matter.setCell({0, 0}, {100, 0, 0, false})
        == MatterError2D::None);
    MatterFacilityOptions2D options;
    options.directed = true; options.edges = kEdge;
    const auto closed = exchangeControlledMatterFacility2D(
        logic, matter, facility, 1, kPorts, kBoth, options);
    CHECK(closed.error == ControlledFacilityError2D::None);
    CHECK(closed.exchange.intake == 0 && closed.exchange.outlet == 0);
    CHECK(logic.tick() == 1 && matter.tick() == 1 && facility.tick() == 1);
    CHECK(matter.cell({0, 0})->gas + matter.cell({1, 0})->gas == 100);
    CHECK(logic.setSource(1, true) == FacilityLogicError2D::None);
    const auto open = exchangeControlledMatterFacility2D(
        logic, matter, facility, 2, kPorts, kBoth, options);
    CHECK(open.error == ControlledFacilityError2D::None);
    CHECK(open.logic.changed.size() == 1);
    CHECK(open.exchange.intake == 20 && open.exchange.outlet == 20);
    CHECK(logic.output(1));
    CHECK(logic.tick() == 2 && matter.tick() == 2 && facility.tick() == 2);
}

TEST_CASE(InvalidBindingsAndBlockedRoutePreserveAllTickOwners) {
    FacilityLogicNetwork2D logic; FacilityNetwork2D facility;
    MatterGrid2D matter;
    setup(logic, facility);
    CHECK(matter.initialize(2, 1) == MatterError2D::None);
    CHECK(matter.setCell({0, 0}, {100, 0, 0, false})
        == MatterError2D::None);
    CHECK(logic.setSource(1, true) == FacilityLogicError2D::None);
    MatterFacilityOptions2D options;
    options.directed = true; options.edges = kEdge;
    const auto beforeLogic = logic.checksum();
    const auto beforeMatter = matter.checksum();
    const auto beforeFacility = facility.checksum();
    constexpr std::array<FacilityControlBinding2D, 1> bad{{
        FacilityControlBinding2D{999, FacilityControlTarget2D::Port,
            10, 0, true}}};
    CHECK(exchangeControlledMatterFacility2D(logic, matter, facility,
        1, kPorts, bad, options).error == ControlledFacilityError2D::Invalid);
    constexpr std::array<FacilityControlBinding2D, 2> duplicate{{
        kBoth[0], kBoth[0]}};
    CHECK(exchangeControlledMatterFacility2D(logic, matter, facility,
        1, kPorts, duplicate, options).error == ControlledFacilityError2D::Invalid);
    constexpr std::array<FacilityControlBinding2D, 1> valveOnly{{FacilityControlBinding2D{
        1, FacilityControlTarget2D::DirectedEdge, 10, 20, false}}};
    const auto blocked = exchangeControlledMatterFacility2D(
        logic, matter, facility, 1, kPorts, valveOnly, options);
    CHECK(blocked.error == ControlledFacilityError2D::Exchange);
    CHECK(blocked.exchange.error == MatterFacilityError2D::Imbalanced);
    CHECK(logic.checksum() == beforeLogic);
    CHECK(matter.checksum() == beforeMatter);
    CHECK(facility.checksum() == beforeFacility);
    CHECK(logic.tick() == 0 && matter.tick() == 0 && facility.tick() == 0);
    CHECK(exchangeControlledMatterFacility2D(logic, matter, facility,
        2, kPorts, kBoth, options).error == ControlledFacilityError2D::InvalidTick);
}

TEST_CASE(MixtureUsesSameControlAndAtomicPublication) {
    FacilityLogicNetwork2D logic; FacilityNetwork2D facility;
    MatterMixture2D matter;
    setup(logic, facility);
    constexpr std::array<std::uint32_t, 1> species{11};
    CHECK(matter.initialize(2, 1, species) == MatterError2D::None);
    MixtureCell2D source; source.gas[0] = 100;
    CHECK(matter.setCell({0, 0}, source) == MatterError2D::None);
    constexpr std::array<MixtureFacilityPort2D, 2> ports{{
        {10, {0, 0}, 11, MatterFacilityChannel2D::Gas,
            MatterFacilityDirection2D::Intake, 20},
        {20, {1, 0}, 11, MatterFacilityChannel2D::Gas,
            MatterFacilityDirection2D::Outlet, 20}}};
    MixtureFacilityOptions2D options;
    options.directed = true; options.edges = kEdge;
    const auto closed = exchangeControlledMixtureFacility2D(
        logic, matter, facility, 1, ports, kBoth, options);
    CHECK(closed.error == ControlledFacilityError2D::None);
    CHECK(closed.exchange.intake[0] == 0);
    CHECK(logic.setSource(1, true) == FacilityLogicError2D::None);
    const auto open = exchangeControlledMixtureFacility2D(
        logic, matter, facility, 2, ports, kBoth, options);
    CHECK(open.error == ControlledFacilityError2D::None);
    CHECK(open.exchange.intake[0] == 20 && open.exchange.outlet[0] == 20);
    CHECK(logic.tick() == 2 && matter.tick() == 2 && facility.tick() == 2);
}

TEST_SUITE_END

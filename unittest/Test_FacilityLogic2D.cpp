#include "AY2D/FacilityLogic2D.h"
#include "AYTest.h"

using namespace ayt::ay2d;

namespace {
constexpr std::uint8_t N = 1, E = 2, S = 4, W = 8;
FacilityLogicNode2D makeNode(std::uint64_t id, std::int32_t x,
    std::int32_t y, FacilityLogicGate2D gate, std::uint8_t input,
    std::uint8_t output) {
    FacilityLogicNode2D value;
    value.id = id; value.cell = {x, y}; value.gate = gate;
    value.inputPorts = input; value.outputPorts = output;
    return value;
}
}

TEST_SUITE(FacilityLogic2DSuite)

TEST_CASE(OneLinkPerTickAndSourceToggle) {
    FacilityLogicNetwork2D logic;
    CHECK(logic.initialize(3, 1) == FacilityLogicError2D::None);
    CHECK(logic.upsert(makeNode(1, 0, 0,
        FacilityLogicGate2D::Source, 0, E)) == FacilityLogicError2D::None);
    CHECK(logic.upsert(makeNode(2, 1, 0,
        FacilityLogicGate2D::Relay, W, E)) == FacilityLogicError2D::None);
    CHECK(logic.upsert(makeNode(3, 2, 0,
        FacilityLogicGate2D::Relay, W, 0)) == FacilityLogicError2D::None);
    const auto revision = logic.topologyRevision();
    CHECK(logic.setSource(1, true) == FacilityLogicError2D::None);
    CHECK(logic.topologyRevision() == revision);
    const auto first = logic.step(1);
    CHECK(first.error == FacilityLogicError2D::None);
    CHECK(first.changed.size() == 1 && first.changed[0].id == 1);
    CHECK(logic.output(1) && !logic.output(2) && !logic.output(3));
    CHECK(logic.step(2).changed.size() == 1);
    CHECK(logic.output(2) && !logic.output(3));
    CHECK(logic.step(3).changed.size() == 1);
    CHECK(logic.output(3));
    CHECK(logic.step(3).error == FacilityLogicError2D::InvalidTick);
    CHECK(logic.setSource(1, false) == FacilityLogicError2D::None);
    CHECK(logic.step(4).changed[0].id == 1);
    CHECK(!logic.output(1) && logic.output(2) && logic.output(3));
    CHECK(logic.step(5).changed[0].id == 2);
    CHECK(logic.step(6).changed[0].id == 3);
    CHECK(!logic.output(3));
}

TEST_CASE(GatesUseOnlyConnectedInputsAndRestoreExactDelay) {
    FacilityLogicNetwork2D logic;
    CHECK(logic.initialize(3, 3) == FacilityLogicError2D::None);
    CHECK(logic.upsert(makeNode(10, 1, 0,
        FacilityLogicGate2D::Source, 0, S)) == FacilityLogicError2D::None);
    CHECK(logic.upsert(makeNode(20, 0, 1,
        FacilityLogicGate2D::Source, 0, E)) == FacilityLogicError2D::None);
    CHECK(logic.upsert(makeNode(30, 1, 1,
        FacilityLogicGate2D::And, N | W, E)) == FacilityLogicError2D::None);
    CHECK(logic.upsert(makeNode(40, 2, 1,
        FacilityLogicGate2D::Not, W, 0)) == FacilityLogicError2D::None);
    CHECK(logic.setSource(10, true) == FacilityLogicError2D::None);
    CHECK(logic.step(1).error == FacilityLogicError2D::None);
    CHECK(logic.step(2).error == FacilityLogicError2D::None);
    CHECK(!logic.output(30)); // Only one of two connected sources is high.
    CHECK(logic.output(40));  // NOT sees the previous low AND output.
    const auto saved = logic.snapshot();
    const auto checksum = logic.checksum();
    FacilityLogicNetwork2D restored;
    CHECK(restored.restore(saved) == FacilityLogicError2D::None);
    CHECK(restored.checksum() == checksum);
    CHECK(restored.setSource(20, true) == FacilityLogicError2D::None);
    CHECK(restored.step(3).error == FacilityLogicError2D::None);
    CHECK(!restored.output(30));
    CHECK(restored.step(4).error == FacilityLogicError2D::None);
    CHECK(restored.output(30));
    CHECK(restored.output(40));
    CHECK(restored.step(5).error == FacilityLogicError2D::None);
    CHECK(!restored.output(40));
    auto invalid = restored.snapshot();
    invalid.nodes[1].cell = invalid.nodes[0].cell;
    const auto before = restored.checksum();
    CHECK(restored.restore(invalid) == FacilityLogicError2D::Invalid);
    CHECK(restored.checksum() == before);
    CHECK(restored.upsert(makeNode(50, 1, 1,
        FacilityLogicGate2D::Relay, W, E)) == FacilityLogicError2D::Invalid);
    CHECK(restored.setSource(30, false) == FacilityLogicError2D::Invalid);
}

TEST_CASE(DirectedPortsAndCyclesHaveStablePreviousTickSemantics) {
    FacilityLogicNetwork2D logic;
    CHECK(logic.initialize(2, 1) == FacilityLogicError2D::None);
    CHECK(logic.upsert(makeNode(1, 0, 0,
        FacilityLogicGate2D::Not, E, E)) == FacilityLogicError2D::None);
    CHECK(logic.upsert(makeNode(2, 1, 0,
        FacilityLogicGate2D::Not, W, W)) == FacilityLogicError2D::None);
    CHECK(logic.step(1).error == FacilityLogicError2D::None);
    CHECK(logic.output(1) && logic.output(2));
    CHECK(logic.step(2).error == FacilityLogicError2D::None);
    CHECK(!logic.output(1) && !logic.output(2));
    const auto oldRevision = logic.topologyRevision();
    auto changed = *logic.node(2);
    changed.outputPorts = E; // No longer faces node 1.
    CHECK(logic.upsert(changed) == FacilityLogicError2D::None);
    CHECK(logic.topologyRevision() == oldRevision + 1);
    CHECK(logic.step(3).error == FacilityLogicError2D::None);
    CHECK(!logic.output(1)); // Unconnected NOT does not energize.
    CHECK(logic.output(2));
}

TEST_SUITE_END

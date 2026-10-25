#include "AY2D/FacilityNetwork2D.h"
#include "AYTest.h"

using namespace ayt::ay2d;

namespace {
constexpr std::uint8_t E = 2, W = 8;

FacilityNode2D endpoint(std::uint64_t id, std::int32_t x,
    std::uint8_t ports) {
    FacilityNode2D node;
    node.id = id;
    node.cell = {x, 0};
    node.resource = 1;
    node.ports = ports;
    return node;
}
}

TEST_SUITE(FacilityNetwork2DSuite)

    TEST_CASE(PrioritySettlementAndConservation) {
        FacilityNetwork2D network;
        CHECK(network.initialize(4, 1) == FacilityError2D::None);
        auto producer = endpoint(1, 0, E);
        producer.production = 100;
        auto junction = endpoint(2, 1, W | E);
        auto high = endpoint(3, 2, W | E);
        high.demand = 80;
        high.priority = 10;
        auto low = endpoint(4, 3, W);
        low.demand = 50;
        CHECK(network.upsert(producer) == FacilityError2D::None);
        CHECK(network.upsert(junction) == FacilityError2D::None);
        CHECK(network.upsert(high) == FacilityError2D::None);
        CHECK(network.upsert(low) == FacilityError2D::None);
        const auto settled = network.step(1);
        CHECK(settled.error == FacilityError2D::None);
        CHECK_INT_EQ(1u, settled.networkCount);
        CHECK_INT_EQ(100u, settled.generated);
        CHECK_INT_EQ(100u, settled.delivered);
        CHECK_INT_EQ(80u, settled.nodes[2].delivered);
        CHECK_INT_EQ(20u, settled.nodes[3].delivered);
        CHECK_INT_EQ(30u, settled.nodes[3].unmet);
        CHECK(settled.nodes[3].networkId == 1);
        CHECK(settled.storedBefore + settled.generated ==
            settled.delivered + settled.storedAfter + settled.spilled);
        CHECK(network.step(1).error == FacilityError2D::InvalidTick);
    }

    TEST_CASE(PortEditsSplitAndRejoinBus) {
        FacilityNetwork2D network;
        CHECK(network.initialize(3, 1) == FacilityError2D::None);
        auto source = endpoint(10, 0, E);
        source.production = 70;
        auto middle = endpoint(20, 1, W | E);
        auto sink = endpoint(30, 2, W);
        sink.demand = 60;
        CHECK(network.upsert(source) == FacilityError2D::None);
        CHECK(network.upsert(middle) == FacilityError2D::None);
        CHECK(network.upsert(sink) == FacilityError2D::None);
        CHECK(network.step(1).delivered == 60);
        const auto oldRevision = network.topologyRevision();
        middle.ports = W;
        CHECK(network.upsert(middle) == FacilityError2D::None);
        CHECK(network.topologyRevision() == oldRevision + 1);
        const auto split = network.step(2);
        CHECK(split.error == FacilityError2D::None);
        CHECK_INT_EQ(2u, split.networkCount);
        CHECK_INT_EQ(0u, split.delivered);
        CHECK_INT_EQ(70u, split.spilled);
        CHECK(split.nodes[2].networkId == 30);
        middle.ports = W | E;
        CHECK(network.upsert(middle) == FacilityError2D::None);
        const auto joined = network.step(3);
        CHECK_INT_EQ(1u, joined.networkCount);
        CHECK_INT_EQ(60u, joined.delivered);
    }

    TEST_CASE(StorageSpillAndResourceIsolation) {
        FacilityNetwork2D network;
        CHECK(network.initialize(3, 1) == FacilityError2D::None);
        auto source = endpoint(1, 0, E);
        source.production = 100;
        source.storageCapacity = 50;
        auto sink = endpoint(2, 1, W | E);
        sink.demand = 20;
        auto other = endpoint(3, 2, W);
        other.resource = 2;
        other.demand = 100;
        CHECK(network.upsert(source) == FacilityError2D::None);
        CHECK(network.upsert(sink) == FacilityError2D::None);
        CHECK(network.upsert(other) == FacilityError2D::None);
        const auto first = network.step(1);
        CHECK_INT_EQ(2u, first.networkCount);
        CHECK_INT_EQ(20u, first.delivered);
        CHECK_INT_EQ(50u, first.storedAfter);
        CHECK_INT_EQ(30u, first.spilled);
        CHECK_INT_EQ(100u, first.nodes[2].unmet);
        source = *network.node(1);
        source.production = 0;
        sink.demand = 40;
        const auto revision = network.topologyRevision();
        CHECK(network.upsert(source) == FacilityError2D::None);
        CHECK(network.upsert(sink) == FacilityError2D::None);
        CHECK(network.topologyRevision() == revision);
        const auto second = network.step(2);
        CHECK_INT_EQ(40u, second.delivered);
        CHECK_INT_EQ(10u, second.storedAfter);
        CHECK_INT_EQ(0u, second.spilled);
        CHECK(second.storedBefore + second.generated ==
            second.delivered + second.storedAfter + second.spilled);
    }

    TEST_CASE(SnapshotValidationIsAtomicAndReplayStable) {
        FacilityNetwork2D network;
        CHECK(network.initialize(2, 1) == FacilityError2D::None);
        auto source = endpoint(2, 0, E);
        source.production = 10;
        auto sink = endpoint(9, 1, W);
        sink.demand = 5;
        CHECK(network.upsert(source) == FacilityError2D::None);
        CHECK(network.upsert(sink) == FacilityError2D::None);
        CHECK(network.step(1).error == FacilityError2D::None);
        const auto saved = network.snapshot();
        const auto signature = network.checksum();
        auto invalid = saved;
        invalid.nodes[1].cell = {0, 0};
        CHECK(network.restore(invalid) == FacilityError2D::Invalid);
        CHECK(network.checksum() == signature);
        invalid = saved;
        invalid.nodes[0].stored = 1;
        CHECK(network.restore(invalid) == FacilityError2D::Invalid);
        CHECK(network.checksum() == signature);
        FacilityNetwork2D replay;
        CHECK(replay.restore(saved) == FacilityError2D::None);
        CHECK(replay.checksum() == signature);
        CHECK(replay.step(2).error == FacilityError2D::None);
        CHECK(network.step(2).error == FacilityError2D::None);
        CHECK(replay.checksum() == network.checksum());
        CHECK(network.upsert(endpoint(10, 1, E)) == FacilityError2D::Invalid);
        CHECK(network.erase(0) == FacilityError2D::NotFound);
    }

TEST_SUITE_END

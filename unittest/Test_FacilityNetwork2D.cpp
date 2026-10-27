#include "AY2D/FacilityNetwork2D.h"
#include "AYTest.h"

#include <array>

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

    TEST_CASE(DirectedTransportRespectsBottlenecksAndPriority) {
        FacilityNetwork2D network;
        CHECK(network.initialize(4, 1) == FacilityError2D::None);
        auto source = endpoint(1, 0, E);
        source.production = 100;
        auto junction = endpoint(2, 1, W | E);
        auto high = endpoint(3, 2, W | E);
        high.demand = 50; high.priority = 10;
        auto low = endpoint(4, 3, W);
        low.demand = 50;
        CHECK(network.upsert(source) == FacilityError2D::None);
        CHECK(network.upsert(junction) == FacilityError2D::None);
        CHECK(network.upsert(high) == FacilityError2D::None);
        CHECK(network.upsert(low) == FacilityError2D::None);
        const std::array<FacilityTransportEdge2D, 3> edges{{
            {1, 2, 60}, {2, 3, 60}, {3, 4, 60}
        }};
        const auto first = network.stepTransport(1, edges, true);
        CHECK(first.error == FacilityError2D::None);
        CHECK_INT_EQ(1u, first.networkCount);
        CHECK_INT_EQ(50u, first.nodes[2].delivered);
        CHECK_INT_EQ(10u, first.nodes[3].delivered);
        CHECK_INT_EQ(40u, first.nodes[3].unmet);
        CHECK_INT_EQ(40u, first.spilled);
        CHECK(first.storedBefore + first.generated == first.delivered
            + first.storedAfter + first.spilled);
        CHECK(first.transfers.size() == 2);
        CHECK(first.transfers[0].sourceId == 1 &&
              first.transfers[0].destinationId == 3 &&
              first.transfers[0].amount == 50 &&
              !first.transfers[0].toStorage);
        CHECK(first.transfers[1].sourceId == 1 &&
              first.transfers[1].destinationId == 4 &&
              first.transfers[1].amount == 10);

        // A one-way valve with only the reverse path blocks the source.
        const std::array<FacilityTransportEdge2D, 1> reverse{{{2, 1, 100}}};
        const auto second = network.stepTransport(2, reverse);
        CHECK(second.error == FacilityError2D::None);
        CHECK_INT_EQ(0u, second.delivered);
        CHECK_INT_EQ(100u, second.spilled);
        CHECK(second.transfers.empty());
    }

    TEST_CASE(TransportInputOrderAndInvalidEdges) {
        FacilityNetwork2D a, b;
        CHECK(a.initialize(3, 1) == FacilityError2D::None);
        CHECK(b.initialize(3, 1) == FacilityError2D::None);
        auto source = endpoint(1, 0, E);
        source.production = 40;
        source.storageCapacity = 20;
        auto middle = endpoint(2, 1, W | E);
        auto sink = endpoint(3, 2, W);
        sink.demand = 30;
        for (auto* network : {&a, &b}) {
            CHECK(network->upsert(source) == FacilityError2D::None);
            CHECK(network->upsert(middle) == FacilityError2D::None);
            CHECK(network->upsert(sink) == FacilityError2D::None);
        }
        const auto before = a.checksum();
        const std::array<FacilityTransportEdge2D, 1> invalid{{{1, 3, 40}}};
        CHECK(a.stepTransport(1, invalid).error == FacilityError2D::Invalid);
        CHECK(a.checksum() == before && a.tick() == 0);
        const std::array<FacilityTransportEdge2D, 2> forward{{
            {1, 2, 40}, {2, 3, 40}
        }};
        const std::array<FacilityTransportEdge2D, 2> shuffled{{
            {2, 3, 40}, {1, 2, 40}
        }};
        const auto left = a.stepTransport(1, forward);
        const auto right = b.stepTransport(1, shuffled);
        CHECK(left.error == FacilityError2D::None);
        CHECK(right.error == FacilityError2D::None);
        CHECK_INT_EQ(30u, left.delivered);
        CHECK_INT_EQ(10u, left.storedAfter);
        CHECK(a.checksum() == b.checksum());
        CHECK(a.stepTransport(1, forward).error == FacilityError2D::InvalidTick);
    }

    TEST_CASE(TransportPrefersLowerResistanceOverFewerHops) {
        FacilityNetwork2D weighted, shuffled, legacy;
        for (auto* network : {&weighted, &shuffled, &legacy}) {
            CHECK(network->initialize(3, 2) == FacilityError2D::None);
            auto nearSource = endpoint(1, 0, E);
            nearSource.production = 10;
            nearSource.storageCapacity = 10;
            auto farSource = endpoint(2, 0, E);
            farSource.cell.y = 1;
            farSource.production = 10;
            farSource.storageCapacity = 10;
            auto nearPipe = endpoint(3, 1, W | E);
            auto farPipe = endpoint(4, 1, W | E);
            farPipe.cell.y = 1;
            auto sink = endpoint(5, 2, W | 4);
            sink.demand = 10;
            auto turn = endpoint(6, 2, W | 1);
            turn.cell.y = 1;
            for (auto node : {nearSource, farSource, nearPipe,
                              farPipe, sink, turn})
                CHECK(network->upsert(node) == FacilityError2D::None);
        }
        const std::array<FacilityTransportEdge2D, 5> edges{{
            {1, 3, 10, 20}, {3, 5, 10, 20},
            {2, 4, 10, 1}, {4, 6, 10, 1}, {6, 5, 10, 1}
        }};
        const std::array<FacilityTransportEdge2D, 5> reversed{{
            edges[4], edges[3], edges[2], edges[1], edges[0]
        }};
        const auto before = weighted.checksum();
        const std::array<FacilityTransportEdge2D, 1> bad{{{1, 3, 10, 0}}};
        CHECK(weighted.stepTransport(1, bad).error == FacilityError2D::Invalid);
        CHECK(weighted.checksum() == before);
        CHECK(weighted.stepTransport(1, edges).error == FacilityError2D::None);
        CHECK(shuffled.stepTransport(1, reversed).error == FacilityError2D::None);
        CHECK(weighted.checksum() == shuffled.checksum());
        CHECK(weighted.node(1)->stored == 10);
        CHECK(weighted.node(2)->stored == 0);
        FacilityNetwork2D restored;
        CHECK(restored.restore(weighted.snapshot()) == FacilityError2D::None);
        CHECK(restored.stepTransport(2, reversed).error == FacilityError2D::None);
        CHECK(weighted.stepTransport(2, edges).error == FacilityError2D::None);
        CHECK(restored.checksum() == weighted.checksum());
        const std::array<FacilityTransportEdge2D, 5> defaults{{
            {1, 3, 10}, {3, 5, 10}, {2, 4, 10}, {4, 6, 10}, {6, 5, 10}
        }};
        CHECK(legacy.stepTransport(1, defaults).error == FacilityError2D::None);
        CHECK(legacy.node(1)->stored == 0);
        CHECK(legacy.node(2)->stored == 10);
    }

TEST_SUITE_END

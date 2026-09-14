#include "AYTest.h"
#include "AY2D/DeterministicGrid2D.h"
#include "AY2D/TileLockstepSession.h"

using namespace ayt::ay2d;
using ayt::math::Fixed32;

namespace {

SimTileCommand addCommand(uint32_t sequence, TileCoord cell, int value) {
    SimTileCommand command{};
    command.sequence = sequence;
    command.cell = cell;
    command.operation = SimTileCommandOp::AddScalar;
    command.scalar = Fixed32::fromInt(value);
    return command;
}

} // namespace

TEST_SUITE(SimLaneTests)
    TEST_CASE(BackendSelectionKeepsBox2DOutOfLockstep) {
        CHECK(selectPhysicsBackend2D(Simulation2DMode::Presentation)
              == PhysicsBackend2DChoice::Box2DPresent);
        CHECK(selectPhysicsBackend2D(Simulation2DMode::ServerAuthoritative)
              == PhysicsBackend2DChoice::Box2DPresent);
        CHECK(selectPhysicsBackend2D(Simulation2DMode::Lockstep)
              == PhysicsBackend2DChoice::DeterministicGridSim);
        CHECK(selectPhysicsBackend2D(Simulation2DMode::BitExactReplay)
              == PhysicsBackend2DChoice::DeterministicGridSim);
    }

    TEST_CASE(SparseStateAppliesGenericDeterministicChannels) {
        SimTileWorld world;
        const TileCoord cell{4, -2};
        world.apply(addCommand(0, cell, 3));

        SimTileCommand bits{};
        bits.cell = cell;
        bits.operation = SimTileCommandOp::SetBits;
        bits.stateBits = 0x5u;
        world.apply(bits);

        SimTileCommand replacement{};
        replacement.cell = cell;
        replacement.operation = SimTileCommandOp::SetTileOverride;
        replacement.tileOverride = 17;
        world.apply(replacement);

        const SimTileState state = world.stateAt(cell);
        CHECK_INT_EQ(state.scalar.truncToInt(), 3);
        CHECK_INT_EQ(state.stateBits, 0x5u);
        CHECK_INT_EQ(state.tileOverride, 17u);
        CHECK_INT_EQ(world.stateCount(), 1u);

        SimTileCommand erase{};
        erase.cell = cell;
        erase.operation = SimTileCommandOp::EraseState;
        world.apply(erase);
        CHECK_INT_EQ(world.stateCount(), 0u);
    }

    TEST_CASE(FrameBarrierWaitsForEveryPeerAndRejectsDuplicates) {
        TileLockstepSession session({.peerCount = 2});
        TileInputFrame peer0{.frame = 0, .peerId = 0};
        peer0.commands.push_back(addCommand(0, {0, 0}, 1));
        CHECK(session.submit(std::move(peer0)) == TileInputSubmitResult::Accepted);
        CHECK(!session.canAdvance());
        CHECK(session.advance() == TileAdvanceResult::WaitingForPeers);

        TileInputFrame duplicate{.frame = 0, .peerId = 0};
        CHECK(session.submit(std::move(duplicate))
              == TileInputSubmitResult::DuplicatePeerFrame);

        TileInputFrame peer1{.frame = 0, .peerId = 1};
        CHECK(session.submit(std::move(peer1)) == TileInputSubmitResult::Accepted);
        CHECK(session.canAdvance());
        CHECK(session.advance() == TileAdvanceResult::Advanced);
        CHECK_INT_EQ(session.nextFrame(), 1u);

        TileInputFrame past{.frame = 0, .peerId = 1};
        CHECK(session.submit(std::move(past)) == TileInputSubmitResult::PastFrame);
    }

    TEST_CASE(ArrivalOrderDoesNotChangeStateOrChecksum) {
        TileLockstepSession a({.peerCount = 2});
        TileLockstepSession b({.peerCount = 2});

        for (uint64_t frame = 0; frame < 100; ++frame) {
            TileInputFrame p0{.frame = frame, .peerId = 0};
            // Reverse vector order; submit canonicalizes by explicit sequence.
            p0.commands.push_back(addCommand(2, {1, 0}, 2));
            p0.commands.push_back(addCommand(1, {0, 0}, 1));

            TileInputFrame p1{.frame = frame, .peerId = 1};
            SimTileCommand bits{};
            bits.sequence = 0;
            bits.cell = {0, 0};
            bits.operation = SimTileCommandOp::SetBits;
            bits.stateBits = 1u << static_cast<uint32_t>(frame % 8);
            p1.commands.push_back(bits);

            TileInputFrame p0Copy = p0;
            TileInputFrame p1Copy = p1;
            CHECK(a.submit(std::move(p0)) == TileInputSubmitResult::Accepted);
            CHECK(a.submit(std::move(p1)) == TileInputSubmitResult::Accepted);
            CHECK(b.submit(std::move(p1Copy)) == TileInputSubmitResult::Accepted);
            CHECK(b.submit(std::move(p0Copy)) == TileInputSubmitResult::Accepted);
            CHECK(a.advance() == TileAdvanceResult::Advanced);
            CHECK(b.advance() == TileAdvanceResult::Advanced);
            CHECK(a.lastChecksum() == b.lastChecksum());
        }

        CHECK_INT_EQ(a.world().stateAt({0, 0}).scalar.truncToInt(), 100);
        CHECK_INT_EQ(a.world().stateAt({1, 0}).scalar.truncToInt(), 200);
        CHECK_INT_EQ(a.completedFrameCount(), 100u);
    }

    TEST_CASE(DuplicateSequenceIsRejectedBeforeBufferMutation) {
        TileLockstepSession session;
        TileInputFrame input{.frame = 0, .peerId = 0};
        input.commands.push_back(addCommand(7, {0, 0}, 1));
        input.commands.push_back(addCommand(7, {1, 0}, 1));
        CHECK(session.submit(std::move(input))
              == TileInputSubmitResult::DuplicateSequence);
        CHECK(!session.canAdvance());
    }

    TEST_CASE(ChecksumEncodingHasGoldenValue) {
        SimTileWorld world;
        world.setState({1, -2}, SimTileState{
            .scalar = Fixed32::fromFloat(1.5f),
            .stateBits = 0xA5u,
            .tileOverride = 7u,
        });
        world.setState({-3, 4}, SimTileState{
            .scalar = Fixed32::fromInt(-1),
            .stateBits = 1u,
            .tileOverride = kNoSimTileOverride,
        });
        CHECK(world.checksum(42) == 12715062382952493499ull);
    }

    // Regression for B-1 (audit 2026-09-14): before the fix, `advance()`
    // iterated the per-frame `std::map<peerId, ...>` in peer-id ascending
    // order, so two peers writing the same cell with `SetTileOverride`
    // (a non-commutative op, last writer wins) diverged across peers.
    // With the fix, commands are flattened and sorted by
    // `(sequence, peerId)`, so the result is determined by the logical
    // order peers agreed to — not by which peer's frame happened to be
    // emplace'd first into the map.
    //
    // Construct the test so the two orderings disagree:
    //   pre-fix  (peerId asc): peer 0 runs first  → tileOverride = 100
    //   post-fix (sequence, peerId asc): peer 1's seq=0 runs first → 200
    // Both orders are internally consistent (a deterministic peer would
    // see the same result on every run), but the result must be 200
    // after the fix regardless of which peer's frame was submitted
    // first.
    TEST_CASE(NonCommutativeOpsAgreeAcrossPeerArrivalOrder) {
        const TileCoord cell{0, 0};

        auto makeSessionAndFeed = [&](bool peer0First) {
            TileLockstepSession session({.peerCount = 2});

            // peer 0: high sequence, low tileOverride
            TileInputFrame p0{.frame = 0, .peerId = 0};
            p0.commands.push_back([&] {
                SimTileCommand c{};
                c.sequence = 1;
                c.cell = cell;
                c.operation = SimTileCommandOp::SetTileOverride;
                c.tileOverride = 100;
                return c;
            }());

            // peer 1: low sequence, high tileOverride
            TileInputFrame p1{.frame = 0, .peerId = 1};
            p1.commands.push_back([&] {
                SimTileCommand c{};
                c.sequence = 0;
                c.cell = cell;
                c.operation = SimTileCommandOp::SetTileOverride;
                c.tileOverride = 200;
                return c;
            }());

            if (peer0First) {
                CHECK(session.submit(std::move(p0))
                      == TileInputSubmitResult::Accepted);
                CHECK(session.submit(std::move(p1))
                      == TileInputSubmitResult::Accepted);
            } else {
                CHECK(session.submit(std::move(p1))
                      == TileInputSubmitResult::Accepted);
                CHECK(session.submit(std::move(p0))
                      == TileInputSubmitResult::Accepted);
            }
            CHECK(session.advance() == TileAdvanceResult::Advanced);
            return session;
        };

        TileLockstepSession a = makeSessionAndFeed(/*peer0First=*/true);
        TileLockstepSession b = makeSessionAndFeed(/*peer0First=*/false);

        // Post-fix: order is (sequence, peerId) asc. Peer 1's
        // seq=0 command runs first (tileOverride=200), then
        // peer 0's seq=1 (overwrite to 100), so the final
        // value is 100. The pre-fix code, by contrast, would
        // apply peer 0 first (seq=1, value=100) then peer 1
        // (seq=0, value=200), giving 200 — i.e. the test
        // fails on the unfixed code.
        CHECK_INT_EQ(a.world().stateAt(cell).tileOverride, 100u);
        CHECK_INT_EQ(b.world().stateAt(cell).tileOverride, 100u);
        CHECK(a.lastChecksum() == b.lastChecksum());
    }
TEST_SUITE_END

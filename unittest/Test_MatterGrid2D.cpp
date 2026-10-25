#include "AY2D/MatterGrid2D.h"
#include "AY2D/MatterBoundaryTransfer2D.h"
#include "AYTest.h"

#include <array>
#include <cstdint>

using namespace ayt::ay2d;

namespace {
struct Totals {
    std::uint64_t gas = 0, liquid = 0;
    std::int64_t heat = 0;
    bool operator==(const Totals&) const = default;
};
Totals totals(const MatterGrid2D& grid) {
    Totals result;
    for (const auto& cell : grid.snapshot().cells) {
        result.gas += cell.gas;
        result.liquid += cell.liquid;
        result.heat += cell.heat;
    }
    return result;
}
}

TEST_SUITE(MatterGrid2DSuite)

    TEST_CASE(GasDiffusesAndSolidBlocksMassWhileConductingHeat) {
        MatterGrid2D grid;
        CHECK(grid.initialize(3, 1) == MatterError2D::None);
        CHECK(grid.setCell({0, 0}, {800, 0, 800, false}) == MatterError2D::None);
        CHECK(grid.setCell({1, 0}, {0, 0, 0, true}) == MatterError2D::None);
        const auto before = totals(grid);
        const auto first = grid.step(1);
        CHECK(first.error == MatterError2D::None);
        CHECK_INT_EQ(2u, first.changedCells);
        CHECK(grid.cell({0, 0})->gas == 800);
        CHECK(grid.cell({1, 0})->gas == 0);
        CHECK(grid.cell({2, 0})->gas == 0);
        CHECK(grid.cell({1, 0})->heat > 0);
        CHECK(totals(grid) == before);
        CHECK_INT_EQ(1u, first.dirtyChunks.size());
        CHECK(grid.step(1).error == MatterError2D::InvalidTick);
    }

    TEST_CASE(LiquidMovesWithSelectableGravityAndAllChannelsConserve) {
        MatterGrid2D grid;
        CHECK(grid.initialize(3, 3) == MatterError2D::None);
        CHECK(grid.setCell({1, 1}, {800, 800, 800, false}) == MatterError2D::None);
        const auto before = totals(grid);
        const auto step = grid.step(1, {0, -1});
        CHECK(step.error == MatterError2D::None);
        CHECK(grid.cell({1, 0})->liquid == 200);
        CHECK(grid.cell({1, 2})->liquid == 0);
        CHECK(step.gasMoved > 0 && step.liquidMoved > 0 && step.heatMoved > 0);
        CHECK(totals(grid) == before);
        for (std::uint64_t tick = 2; tick <= 20; ++tick) {
            CHECK(grid.step(tick, {0, -1}).error == MatterError2D::None);
            CHECK(totals(grid) == before);
        }
        CHECK(grid.step(21, {1, 1}).error == MatterError2D::Invalid);
        CHECK(grid.tick() == 20);
    }

    TEST_CASE(SnapshotRestoreAndInvalidEditAreAtomic) {
        MatterGrid2D grid;
        CHECK(grid.initialize(2, 2) == MatterError2D::None);
        CHECK(grid.setCell({0, 0}, {10, 20, -30, false}) == MatterError2D::None);
        CHECK(grid.setCell({1, 1}, {0, 0, 40, true}) == MatterError2D::None);
        CHECK(grid.setCell({0, 0}, {1, 0, 0, true}) == MatterError2D::Invalid);
        CHECK(grid.cell({0, 0})->gas == 10);
        CHECK(grid.step(1).error == MatterError2D::None);
        const auto saved = grid.snapshot();
        const auto signature = grid.checksum();
        auto invalid = saved;
        invalid.cells[0].gas = MatterGrid2D::kMaxMass + 1;
        CHECK(grid.restore(invalid) == MatterError2D::Invalid);
        CHECK(grid.checksum() == signature);
        invalid = saved;
        invalid.cells.pop_back();
        CHECK(grid.restore(invalid) == MatterError2D::Invalid);
        CHECK(grid.checksum() == signature);
        MatterGrid2D restored;
        CHECK(restored.restore(saved) == MatterError2D::None);
        CHECK(restored.checksum() == signature);
        CHECK(restored.step(2).error == MatterError2D::None);
        CHECK(grid.step(2).error == MatterError2D::None);
        CHECK(restored.checksum() == grid.checksum());
    }

    TEST_CASE(DirtyChunksCrossBoundaryWithoutChangingMass) {
        MatterGrid2D grid;
        CHECK(grid.initialize(64, 1) == MatterError2D::None);
        CHECK(grid.setCell({31, 0}, {800, 0, 0, false}) == MatterError2D::None);
        const auto result = grid.step(1);
        CHECK(result.error == MatterError2D::None);
        CHECK_INT_EQ(2u, result.dirtyChunks.size());
        CHECK(result.dirtyChunks[0].x == 0);
        CHECK(result.dirtyChunks[1].x == 1);
        CHECK(totals(grid).gas == 800);
    }

    TEST_CASE(PhaseRuleConservesMassAndLatentEnergy) {
        MatterGrid2D grid;
        CHECK(grid.initialize(1, 1) == MatterError2D::None);
        CHECK(grid.setCell({0, 0}, {0, 10, 100, false})
            == MatterError2D::None);
        const MatterPhaseRule2D rule{-20, 20, 5, 4};
        const auto first = grid.stepWithPhase(1, {0, 1}, rule);
        CHECK(first.error == MatterError2D::None);
        CHECK(first.evaporated == 4 && first.condensed == 0);
        CHECK(first.changedCells == 1 && first.dirtyChunks.size() == 1);
        CHECK(grid.cell({0, 0})->gas == 4);
        CHECK(grid.cell({0, 0})->liquid == 6);
        CHECK(grid.cell({0, 0})->heat == 80);
        const auto second = grid.stepWithPhase(2, {0, 1}, rule);
        CHECK(second.evaporated == 4);
        CHECK(grid.cell({0, 0})->heat
            + static_cast<std::int64_t>(grid.cell({0, 0})->gas) * 5 == 100);
        CHECK(grid.cell({0, 0})->gas + grid.cell({0, 0})->liquid == 10);
        const auto before = grid.checksum();
        CHECK(grid.stepWithPhase(3, {0, 1}, {20, 20, 5, 4}).error
            == MatterError2D::Invalid);
        CHECK(grid.checksum() == before && grid.tick() == 2);
        CHECK(grid.stepWithPhase(3, {0, 1}, {-20, 20, 0, 4}).error
            == MatterError2D::Invalid);
        CHECK(grid.checksum() == before);
    }

    TEST_CASE(CondensationAndTransportShareOneAtomicTick) {
        MatterGrid2D grid;
        CHECK(grid.initialize(2, 1) == MatterError2D::None);
        CHECK(grid.setCell({0, 0}, {16, 0, -100, false})
            == MatterError2D::None);
        const auto before = totals(grid);
        constexpr std::int64_t latent = 4;
        const auto result = grid.stepWithPhase(1, {0, 1},
            {-20, 20, latent, 8});
        CHECK(result.error == MatterError2D::None);
        CHECK(result.condensed > 0 && result.evaporated == 0);
        CHECK(result.gasMoved > 0);
        const auto after = totals(grid);
        CHECK(after.gas + after.liquid == before.gas + before.liquid);
        CHECK(after.heat + latent * static_cast<std::int64_t>(after.gas)
            == before.heat + latent * static_cast<std::int64_t>(before.gas));
        CHECK(grid.tick() == 1);
        MatterGrid2D restored;
        CHECK(restored.restore(grid.snapshot()) == MatterError2D::None);
        CHECK(restored.checksum() == grid.checksum());
    }

    TEST_CASE(BoundaryTransfersConserveTwoRegionsAndRollbackWholeBatch) {
        MatterGrid2D first, second;
        CHECK(first.initialize(2, 1) == MatterError2D::None);
        CHECK(second.initialize(2, 1) == MatterError2D::None);
        CHECK(first.setCell({0, 0}, {100, 50, 300, false})
            == MatterError2D::None);
        CHECK(second.setCell({0, 0}, {10, 5, -100, false})
            == MatterError2D::None);
        CHECK(second.setCell({1, 0}, {0, 0, 0, true})
            == MatterError2D::None);
        const auto beforeA = totals(first), beforeB = totals(second);
        const std::array transfer{
            MatterBoundaryTransfer2D{{0, 0}, {0, 0}, true, 30, 10, 40},
            MatterBoundaryTransfer2D{{0, 0}, {0, 0}, false, 5, 0, 10}};
        const auto report = transferMatterBoundary2D(first, second, transfer);
        CHECK(report.error == MatterError2D::None);
        CHECK(report.gasMoved == 35 && report.liquidMoved == 10
            && report.heatMoved == 50);
        CHECK(report.changedFirst == 1 && report.changedSecond == 1);
        CHECK(report.dirtyFirst.size() == 1 && report.dirtySecond.size() == 1);
        CHECK(first.cell({0, 0})->gas == 75);
        CHECK(first.cell({0, 0})->liquid == 40);
        CHECK(first.cell({0, 0})->heat == 270);
        CHECK(second.cell({0, 0})->gas == 35);
        CHECK(second.cell({0, 0})->liquid == 15);
        CHECK(second.cell({0, 0})->heat == -70);
        CHECK(totals(first).gas + totals(second).gas
            == beforeA.gas + beforeB.gas);
        CHECK(totals(first).liquid + totals(second).liquid
            == beforeA.liquid + beforeB.liquid);
        CHECK(totals(first).heat + totals(second).heat
            == beforeA.heat + beforeB.heat);

        const auto checksumA = first.checksum(), checksumB = second.checksum();
        const std::array overdraw{
            MatterBoundaryTransfer2D{{0, 0}, {0, 0}, true, 70, 0, 0},
            MatterBoundaryTransfer2D{{0, 0}, {0, 0}, true, 10, 0, 0}};
        const auto rejected = transferMatterBoundary2D(first, second, overdraw);
        CHECK(rejected.error == MatterError2D::Capacity);
        CHECK(rejected.gasMoved == 0 && rejected.changedFirst == 0);
        CHECK(first.checksum() == checksumA && second.checksum() == checksumB);
        const std::array blocked{
            MatterBoundaryTransfer2D{{0, 0}, {1, 0}, true, 1, 0, 0}};
        CHECK(transferMatterBoundary2D(first, second, blocked).error
            == MatterError2D::Invalid);
        const std::array conduction{
            MatterBoundaryTransfer2D{{0, 0}, {1, 0}, true, 0, 0, 20}};
        CHECK(transferMatterBoundary2D(first, second, conduction).error
            == MatterError2D::None);
        CHECK(second.cell({1, 0})->heat == 20);
        CHECK(first.step(1).error == MatterError2D::None);
        CHECK(transferMatterBoundary2D(first, second, conduction).error
            == MatterError2D::InvalidTick);
    }

    TEST_CASE(BoundaryLedgerMakesRetriesNoOpsAndRestoresWithGrids) {
        MatterGrid2D first, second;
        CHECK(first.initialize(1, 1) == MatterError2D::None);
        CHECK(second.initialize(1, 1) == MatterError2D::None);
        CHECK(first.setCell({0, 0}, {100, 0, 100, false})
            == MatterError2D::None);
        const std::array moves{
            MatterBoundaryTransfer2D{{0, 0}, {0, 0}, true, 30, 0, 20}};
        MatterBoundaryLedger2D ledger;
        auto report = ledger.applyOnce("world/tick0/a-b", "a", "b",
                                       first, second, moves);
        CHECK(report.error == MatterError2D::None && !report.replayed);
        CHECK(report.gasMoved == 30 && report.heatMoved == 20);
        CHECK(ledger.receiptCount() == 1);
        const auto firstSaved = first.snapshot(), secondSaved = second.snapshot();
        const auto saved = ledger.snapshot();
        report = ledger.applyOnce("world/tick0/a-b", "a", "b",
                                  first, second, moves);
        CHECK(report.error == MatterError2D::None && report.replayed);
        CHECK(report.gasMoved == 0 && report.changedFirst == 0);
        CHECK(first.snapshot().cells == firstSaved.cells);
        CHECK(second.snapshot().cells == secondSaved.cells);
        const std::array changed{
            MatterBoundaryTransfer2D{{0, 0}, {0, 0}, true, 31, 0, 20}};
        CHECK(ledger.applyOnce("world/tick0/a-b", "a", "b", first,
                               second, changed).error == MatterError2D::Invalid);
        CHECK(ledger.applyOnce("world/tick0/a-b", "b", "a", first,
                               second, moves).error == MatterError2D::Invalid);
        const std::array tooMuch{
            MatterBoundaryTransfer2D{{0, 0}, {0, 0}, true, 71, 0, 0}};
        CHECK(ledger.applyOnce("failed", "a", "b", first,
                               second, tooMuch).error == MatterError2D::Capacity);
        CHECK(ledger.receiptCount() == 1);

        MatterGrid2D loadedFirst, loadedSecond;
        CHECK(loadedFirst.restore(firstSaved) == MatterError2D::None);
        CHECK(loadedSecond.restore(secondSaved) == MatterError2D::None);
        MatterBoundaryLedger2D loadedLedger;
        CHECK(loadedLedger.restore(saved));
        CHECK(loadedLedger.applyOnce("world/tick0/a-b", "a", "b",
                                     loadedFirst, loadedSecond, moves).replayed);
        CHECK(loadedLedger.applyOnce("world/tick0/a-b", "a", "b",
                                     loadedFirst, loadedFirst, moves).error
              == MatterError2D::Invalid);
        CHECK(loadedFirst.snapshot().cells == firstSaved.cells);
        auto malformed = saved;
        malformed.receipts.push_back(saved.receipts.front());
        CHECK(!loadedLedger.restore(malformed));
        malformed = saved;
        malformed.receipts.front().transfers.front().gas
            = MatterGrid2D::kMaxMass + 1;
        CHECK(!loadedLedger.restore(malformed));
        CHECK(loadedLedger.receiptCount() == 1);
        CHECK(loadedFirst.step(1).error == MatterError2D::None);
        CHECK(loadedSecond.step(1).error == MatterError2D::None);
        CHECK(loadedLedger.applyOnce("world/tick0/a-b", "a", "b",
                                     loadedFirst, loadedSecond, moves).error
              == MatterError2D::InvalidTick);
        loadedLedger.forgetBeforeTick(1);
        CHECK(loadedLedger.receiptCount() == 0);
    }

TEST_SUITE_END

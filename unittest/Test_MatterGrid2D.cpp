#include "AY2D/MatterGrid2D.h"
#include "AYTest.h"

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

TEST_SUITE_END

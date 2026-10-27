#include "AY2D/TileWalkGrid2D.h"
#include "AYTest.h"

#include <vector>

using namespace ayt::ay2d;

TEST_SUITE(TileWalkGrid2DSuite)

    TEST_CASE(RoutesAroundSolidAndRefreshesEditedChunks) {
        Tilemap map;
        map.cols = 4; map.rows = 3;
        map.tileCollisionFlags[7] = CollisionFlags::Solid;
        map.tileCollisionFlags[8] = CollisionFlags::Hazard;
        TileEditJournal2D journal(map);
        TileWalkGrid2D grid;
        std::vector<TileCoord> path{{99, 99}};
        CHECK(grid.build(journal) == TileWalkStatus2D::Ok);
        CHECK(journal.apply(journal.token(), {{{1, 1}, 0, 7}, {{2, 0}, 0, 8}})
            == TileEditStatus2D::Ok);
        CHECK(grid.findPath(journal, {0, 1}, {3, 1}, 12, path)
            == TileWalkStatus2D::Stale);
        CHECK(path.size() == 1 && path[0].x == 99);
        CHECK(grid.sync(journal) == TileWalkStatus2D::Ok);
        CHECK(grid.findPath(journal, {0, 1}, {3, 1}, 12, path)
            == TileWalkStatus2D::Ok);
        CHECK(path.size() == 6);
        CHECK(path[1].x == 0 && path[1].y == 0);
        CHECK(path[3].x == 2 && path[3].y == 0); // Hazard is passable.
        CHECK(journal.apply(journal.token(), {{{1, 1}, 7, 0}})
            == TileEditStatus2D::Ok);
        CHECK(grid.sync(journal) == TileWalkStatus2D::Ok);
        CHECK(grid.findPath(journal, {0, 1}, {3, 1}, 12, path)
            == TileWalkStatus2D::Ok);
        CHECK(path.size() == 4 && path[1].x == 1 && path[1].y == 1);
    }

    TEST_CASE(BudgetBlockersAndFailedQueriesPreserveOutput) {
        Tilemap map;
        map.cols = map.rows = 3;
        map.tileCollisionFlags[1] = CollisionFlags::Solid;
        TileEditJournal2D journal(map);
        TileWalkGrid2D grid;
        CHECK(grid.build(journal, CollisionFlags::None) == TileWalkStatus2D::Invalid);
        CHECK(grid.build(journal, CollisionFlags::Empty) == TileWalkStatus2D::Invalid);
        CHECK(grid.build(journal) == TileWalkStatus2D::Ok);
        std::vector<TileCoord> path{{44, 44}};
        CHECK(grid.findPath(journal, {0, 0}, {2, 2}, 1, path)
            == TileWalkStatus2D::BudgetExceeded);
        CHECK(path.size() == 1 && path[0].x == 44);
        CHECK(grid.findPath(journal, {-1, 0}, {2, 2}, 9, path)
            == TileWalkStatus2D::Invalid);
        CHECK(journal.apply(journal.token(), {{{2, 2}, 0, 1}})
            == TileEditStatus2D::Ok);
        CHECK(grid.sync(journal) == TileWalkStatus2D::Ok);
        CHECK(grid.findPath(journal, {0, 0}, {2, 2}, 9, path)
            == TileWalkStatus2D::NoPath);
        CHECK(path.size() == 1 && path[0].x == 44);
    }

    TEST_CASE(ResetAndExternalMutation) {
        Tilemap map;
        map.cols = map.rows = 2;
        TileEditJournal2D journal(map);
        TileWalkGrid2D grid;
        CHECK(grid.build(journal) == TileWalkStatus2D::Ok);
        std::vector<TileCoord> path;
        map.setTile(TileCoord{0, 0}, 3);
        CHECK(grid.sync(journal) == TileWalkStatus2D::ExternalMutation);
        CHECK(grid.findPath(journal, {0, 0}, {1, 1}, 4, path)
            == TileWalkStatus2D::ExternalMutation);
        CHECK(journal.resetBaseline());
        CHECK(grid.sync(journal) == TileWalkStatus2D::Ok);
        CHECK(grid.findPath(journal, {0, 0}, {1, 1}, 4, path)
            == TileWalkStatus2D::Ok);
        CHECK(path.size() == 3);
    }

    TEST_CASE(DistantDirtyChunkAndHistoryOverflow) {
        Tilemap map;
        map.cols = 65; map.rows = 1;
        map.tileCollisionFlags[1] = CollisionFlags::Solid;
        TileEditJournal2D journal(map);
        TileWalkGrid2D grid;
        CHECK(grid.build(journal) == TileWalkStatus2D::Ok);
        std::vector<TileCoord> path;
        CHECK(grid.findPath(journal, {0, 0}, {64, 0}, 65, path)
            == TileWalkStatus2D::Ok);
        CHECK(path.size() == 65);
        CHECK(journal.apply(journal.token(), {{{64, 0}, 0, 1}})
            == TileEditStatus2D::Ok);
        CHECK(grid.sync(journal) == TileWalkStatus2D::Ok);
        CHECK(grid.findPath(journal, {0, 0}, {64, 0}, 65, path)
            == TileWalkStatus2D::NoPath);
        for (std::size_t i = 0; i < TileEditJournal2D::kHistoryRevisions + 1; ++i) {
            const auto oldId = static_cast<std::uint32_t>(i % 2);
            CHECK(journal.apply(journal.token(), {{{32, 0}, oldId, 1u - oldId}})
                == TileEditStatus2D::Ok);
        }
        CHECK(grid.findPath(journal, {0, 0}, {31, 0}, 65, path)
            == TileWalkStatus2D::Stale);
        CHECK(grid.sync(journal) == TileWalkStatus2D::Ok);
        CHECK(grid.findPath(journal, {0, 0}, {31, 0}, 65, path)
            == TileWalkStatus2D::Ok);
    }

    TEST_CASE(CollisionMetadataNeedsExplicitBuild) {
        Tilemap map;
        map.cols = 3; map.rows = 1;
        map.defaultTileId = 2;
        TileEditJournal2D journal(map);
        TileWalkGrid2D grid;
        CHECK(grid.build(journal) == TileWalkStatus2D::Ok);
        map.tileCollisionFlags[2] = CollisionFlags::Solid;
        // Tile-ID revisions do not cover collision metadata changes.
        CHECK(grid.build(journal) == TileWalkStatus2D::Ok);
        std::vector<TileCoord> path;
        CHECK(grid.findPath(journal, {0, 0}, {2, 0}, 3, path)
            == TileWalkStatus2D::NoPath);
        map.tileCollisionFlags[2] = CollisionFlags::Hazard;
        CHECK(grid.build(journal, CollisionFlags::Solid | CollisionFlags::Hazard)
            == TileWalkStatus2D::Ok);
        CHECK(grid.findPath(journal, {0, 0}, {2, 0}, 3, path)
            == TileWalkStatus2D::NoPath);
        CHECK(grid.build(journal, CollisionFlags::Solid) == TileWalkStatus2D::Ok);
        CHECK(grid.findPath(journal, {0, 0}, {2, 0}, 3, path)
            == TileWalkStatus2D::Ok);
    }

    TEST_CASE(FootprintFindsWideDetourAndTemporaryBlocks) {
        Tilemap map;
        map.cols = 5; map.rows = 4;
        map.tileCollisionFlags[7] = CollisionFlags::Solid;
        TileEditJournal2D journal(map);
        CHECK(journal.apply(journal.token(), {{{2, 1}, 0, 7}})
            == TileEditStatus2D::Ok);
        TileWalkGrid2D grid;
        CHECK(grid.build(journal) == TileWalkStatus2D::Ok);
        std::vector<TileCoord> path;
        CHECK(grid.findPath(journal, {0, 0}, {3, 0}, 20, path)
            == TileWalkStatus2D::Ok);
        CHECK(path.size() == 4);
        CHECK(grid.findPathForFootprint(journal, {0, 0}, {3, 0},
            {2, 2}, {}, 20, path) == TileWalkStatus2D::Ok);
        CHECK(path.size() == 8);
        CHECK(path[2].x == 0 && path[2].y == 2);
        CHECK(path[5].x == 3 && path[5].y == 2);
        const std::vector<TileCoord> temporary{{1, 2}, {1, 2}};
        CHECK(grid.findPathForFootprint(journal, {0, 0}, {3, 0},
            {2, 2}, temporary, 20, path) == TileWalkStatus2D::NoPath);
        CHECK(path.size() == 8);
        CHECK(grid.findPathForFootprint(journal, {0, 0}, {3, 0},
            {1, 1}, std::vector<TileCoord>{{1, 0}}, 20, path)
            == TileWalkStatus2D::Ok);
        CHECK(path.size() == 8);
        CHECK(path[1].x == 0 && path[1].y == 1);
    }

    TEST_CASE(FootprintRejectsInvalidInputsAndStaleMap) {
        Tilemap map;
        map.cols = map.rows = 3;
        TileEditJournal2D journal(map);
        TileWalkGrid2D grid;
        CHECK(grid.build(journal) == TileWalkStatus2D::Ok);
        std::vector<TileCoord> path{{99, 99}};
        CHECK(grid.findPathForFootprint(journal, {0, 0}, {1, 1},
            {0, 1}, {}, 9, path) == TileWalkStatus2D::Invalid);
        CHECK(grid.findPathForFootprint(journal, {0, 0}, {1, 1},
            {17, 1}, {}, 9, path) == TileWalkStatus2D::Invalid);
        CHECK(grid.findPathForFootprint(journal, {0, 0}, {1, 1},
            {1, 1}, std::vector<TileCoord>{{3, 0}}, 9, path)
            == TileWalkStatus2D::Invalid);
        CHECK(grid.findPathForFootprint(journal, {2, 2}, {1, 1},
            {2, 2}, {}, 9, path) == TileWalkStatus2D::NoPath);
        CHECK(path.size() == 1 && path[0].x == 99);
        CHECK(journal.apply(journal.token(), {{{1, 1}, 0, 1}})
            == TileEditStatus2D::Ok);
        CHECK(grid.findPathForFootprint(journal, {0, 0}, {1, 1},
            {2, 1}, {}, 9, path) == TileWalkStatus2D::Stale);
        CHECK(grid.sync(journal) == TileWalkStatus2D::Ok);
        CHECK(grid.findPathForFootprint(journal, {0, 0}, {1, 1},
            {2, 1}, {}, 1, path) == TileWalkStatus2D::BudgetExceeded);
        CHECK(path.size() == 1 && path[0].x == 99);
    }

    TEST_CASE(PlanReusesUnaffectedRouteAndRejectsChangedRemainder) {
        Tilemap map;
        map.cols = 4; map.rows = 3;
        map.tileCollisionFlags[7] = CollisionFlags::Solid;
        TileEditJournal2D journal(map);
        TileWalkGrid2D grid;
        CHECK(grid.build(journal) == TileWalkStatus2D::Ok);
        TileWalkPlan2D plan;
        CHECK(grid.planPathForFootprint(journal, {0, 0}, {3, 0},
            {1, 1}, {}, 12, plan) == TileWalkStatus2D::Ok);
        CHECK(plan.cells.size() == 4 && plan.token == grid.token());
        TileEditToken2D validated{77, 77};
        CHECK(journal.apply(journal.token(), {{{0, 2}, 0, 7}})
            == TileEditStatus2D::Ok);
        CHECK(grid.validateRemainingPath(journal, plan, 1, {}, validated)
            == TileWalkStatus2D::Stale);
        CHECK(validated.generation == 77);
        CHECK(grid.sync(journal) == TileWalkStatus2D::Ok);
        CHECK(grid.validateRemainingPath(journal, plan, 1, {}, validated)
            == TileWalkStatus2D::Ok);
        CHECK(validated == grid.token() && validated != plan.token);
        CHECK(grid.validateRemainingPath(journal, plan, 1,
            std::vector<TileCoord>{{2, 0}}, validated)
            == TileWalkStatus2D::NoPath);
        CHECK(validated == grid.token());
        CHECK(journal.apply(journal.token(), {{{2, 0}, 0, 7}})
            == TileEditStatus2D::Ok);
        CHECK(grid.sync(journal) == TileWalkStatus2D::Ok);
        CHECK(grid.validateRemainingPath(journal, plan, 1, {}, validated)
            == TileWalkStatus2D::NoPath);
        CHECK(grid.validateRemainingPath(journal, plan, 3, {}, validated)
            == TileWalkStatus2D::Ok); // Already passed the changed cell.
        CHECK(journal.resetBaseline());
        CHECK(grid.sync(journal) == TileWalkStatus2D::Ok);
        CHECK(grid.validateRemainingPath(journal, plan, 3, {}, validated)
            == TileWalkStatus2D::Stale);
    }

    TEST_CASE(PlanCapacityAndMalformedRoutePreserveReceipt) {
        Tilemap map;
        map.cols = 4097; map.rows = 1;
        TileEditJournal2D journal(map);
        TileWalkGrid2D grid;
        CHECK(grid.build(journal) == TileWalkStatus2D::Ok);
        TileWalkPlan2D plan;
        plan.cells.push_back({9, 0});
        CHECK(grid.planPathForFootprint(journal, {0, 0}, {4096, 0},
            {1, 1}, {}, 4097, plan) == TileWalkStatus2D::Capacity);
        CHECK(plan.cells.size() == 1 && plan.cells[0].x == 9);
        plan.token = grid.token();
        plan.cells.push_back({12, 0});
        TileEditToken2D validated{88, 88};
        CHECK(grid.validateRemainingPath(journal, plan, 0, {}, validated)
            == TileWalkStatus2D::Invalid);
        CHECK(validated.generation == 88);
    }

    TEST_CASE(WeightedRouteAvoidsExpensiveCellsAndRespectsTemporaryWalls) {
        Tilemap map;
        map.cols = 3; map.rows = 2;
        TileEditJournal2D journal(map);
        TileWalkGrid2D grid;
        CHECK(grid.build(journal) == TileWalkStatus2D::Ok);
        const std::vector<TileWalkCellCost2D> costs{{{1, 0}, 9}};
        std::vector<TileCoord> path{{99, 99}};
        std::uint64_t total = 77;
        CHECK(grid.findLeastCostPath(journal, {0, 0}, {2, 0}, costs,
            {}, 6, path, total) == TileWalkStatus2D::Ok);
        CHECK(total == 4 && path.size() == 5);
        CHECK(path[1].x == 0 && path[1].y == 1);
        CHECK(grid.findLeastCostPath(journal, {0, 0}, {2, 0}, costs,
            std::vector<TileCoord>{{1, 1}}, 6, path, total)
            == TileWalkStatus2D::Ok);
        CHECK(total == 10 && path.size() == 3);
        CHECK(path[1].x == 1 && path[1].y == 0);
        CHECK(grid.findLeastCostPath(journal, {0, 0}, {2, 0}, costs,
            {}, 1, path, total) == TileWalkStatus2D::BudgetExceeded);
        CHECK(total == 10 && path.size() == 3);
    }

    TEST_CASE(WeightedRouteRejectsBadCostsAndOldSnapshots) {
        Tilemap map;
        map.cols = map.rows = 2;
        TileEditJournal2D journal(map);
        TileWalkGrid2D grid;
        CHECK(grid.build(journal) == TileWalkStatus2D::Ok);
        std::vector<TileCoord> path{{88, 88}};
        std::uint64_t total = 44;
        CHECK(grid.findLeastCostPath(journal, {0, 0}, {1, 1},
            std::vector<TileWalkCellCost2D>{{{1, 0}, 0}}, {}, 4,
            path, total) == TileWalkStatus2D::Invalid);
        CHECK(grid.findLeastCostPath(journal, {0, 0}, {1, 1},
            std::vector<TileWalkCellCost2D>{{{1, 0}, 2}, {{1, 0}, 3}}, {}, 4,
            path, total) == TileWalkStatus2D::Invalid);
        CHECK(grid.findLeastCostPath(journal, {0, 0}, {1, 1},
            {}, std::vector<TileCoord>{{2, 0}}, 4,
            path, total) == TileWalkStatus2D::Invalid);
        CHECK(path.size() == 1 && path[0].x == 88 && total == 44);
        CHECK(grid.findLeastCostPath(journal, {0, 0}, {1, 1},
            {}, {}, 4, path, total) == TileWalkStatus2D::Ok);
        CHECK(total == 2 && path.size() == 3);
        CHECK(path[1].x == 1 && path[1].y == 0); // Row-major tie.
        CHECK(journal.apply(journal.token(), {{{0, 1}, 0, 1}})
            == TileEditStatus2D::Ok);
        CHECK(grid.findLeastCostPath(journal, {0, 0}, {1, 1},
            {}, {}, 4, path, total) == TileWalkStatus2D::Stale);
        CHECK(total == 2 && path.size() == 3);
    }

    TEST_CASE(ProjectAnchorCentersUsesAuthoredWorldFrame) {
        Tilemap map;
        map.cols = 4; map.rows = 3;
        map.tileWidth = 10; map.tileHeight = 20;
        map.cellOrigin = {-30.0f, 5.0f};
        std::vector<ayt::math::FVector2> points{{99.0f, 99.0f}};
        CHECK(projectTileWalkAnchors2D(map,
            std::vector<TileCoord>{{0, 0}, {2, 1}}, {2, 2}, points)
            == TileWalkStatus2D::Ok);
        CHECK(points.size() == 2);
        CHECK(points[0].x == -20.0f && points[0].y == 25.0f);
        CHECK(points[1].x == 0.0f && points[1].y == 45.0f);
        CHECK(projectTileWalkAnchors2D(map,
            std::vector<TileCoord>{{3, 2}}, {2, 2}, points)
            == TileWalkStatus2D::Invalid);
        CHECK(points.size() == 2 && points[0].x == -20.0f);
        CHECK(projectTileWalkAnchors2D(map, {}, {1, 1}, points)
            == TileWalkStatus2D::Invalid);
    }

TEST_SUITE_END

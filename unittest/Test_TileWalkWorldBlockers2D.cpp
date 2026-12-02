#include "AY2D/TileWalkWorldBlockers2D.h"
#include "AYTest.h"

#include <vector>

using namespace ayt::ay2d;

TEST_SUITE(TileWalkWorldBlockers2DSuite)

    TEST_CASE(HalfOpenShiftedBoxesProduceSortedUniqueCellsAndAffectRoute) {
        Tilemap map;
        map.cols = map.rows = 4;
        map.tileWidth = map.tileHeight = 10;
        map.cellOrigin = {-20.0f, -20.0f};
        const std::vector<TileWalkWorldAabb2D> boxes{
            {{-10.0f, -20.0f}, {0.0f, -10.0f}},
            {{-20.0f, -20.0f}, {-10.0f, -10.0f}},
            {{-10.0f, -20.0f}, {0.0f, -10.0f}},
            {{100.0f, 100.0f}, {110.0f, 110.0f}}};
        std::vector<TileCoord> cells;
        CHECK(rasterizeTileWalkWorldBlockers2D(map, boxes, cells)
            == TileWalkStatus2D::Ok);
        CHECK(cells.size() == 2);
        CHECK(cells[0].x == 0 && cells[0].y == 0);
        CHECK(cells[1].x == 1 && cells[1].y == 0);
        TileEditJournal2D journal(map);
        TileWalkGrid2D grid;
        CHECK(grid.build(journal) == TileWalkStatus2D::Ok);
        std::vector<TileCoord> path;
        CHECK(grid.findPathForFootprint(journal, {2, 0}, {0, 1},
            {1, 1}, cells, 16, path) == TileWalkStatus2D::Ok);
        CHECK(path.size() == 4);
        CHECK(path[1].x == 2 && path[1].y == 1);
    }

    TEST_CASE(LargeFiniteBlockersAreClippedToGrid) {
        Tilemap map;
        map.cols = map.rows = 2;
        map.tileWidth = map.tileHeight = 16;
        const TileWalkWorldAabb2D boxes[] = {{{-3e11f, 0.0f}, {3e11f, 16.0f}}};
        std::vector<TileCoord> cells;
        CHECK(rasterizeTileWalkWorldBlockers2D(map, boxes, cells) == TileWalkStatus2D::Ok);
        CHECK(cells.size() == 2);
        if (cells.size() == 2) {
            CHECK(cells[0].x == 0 && cells[0].y == 0);
            CHECK(cells[1].x == 1 && cells[1].y == 0);
        }
    }

    TEST_CASE(InvalidAndCapacityKeepPreviousOutput) {
        Tilemap map;
        map.cols = map.rows = 65;
        map.tileWidth = map.tileHeight = 1;
        std::vector<TileCoord> cells{{99, 99}};
        CHECK(rasterizeTileWalkWorldBlockers2D(map,
            std::vector<TileWalkWorldAabb2D>{{{0, 0}, {65, 65}}}, cells)
            == TileWalkStatus2D::Capacity);
        CHECK(cells.size() == 1 && cells[0].x == 99);
        CHECK(rasterizeTileWalkWorldBlockers2D(map,
            std::vector<TileWalkWorldAabb2D>{{{1, 1}, {1, 2}}}, cells)
            == TileWalkStatus2D::Invalid);
        CHECK(cells.size() == 1 && cells[0].x == 99);
        map.tileWidth = 0;
        CHECK(rasterizeTileWalkWorldBlockers2D(map, {}, cells)
            == TileWalkStatus2D::Invalid);
    }

TEST_SUITE_END

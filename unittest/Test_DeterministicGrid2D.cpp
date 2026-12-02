#include "AYTest.h"
#include "AY2D/DeterministicGrid2D.h"

using namespace ayt::ay2d;
using ayt::math::Fixed32;
using ayt::math::FixedVec2;

namespace {

class FixtureQuery final : public ITileCollisionQuery {
public:
    enum class Shape { None, WallX2, FloorY0, WallXMinus2 } shape = Shape::None;

    CollisionFlags flagsAt(TileCoord cell) const noexcept override {
        const bool solid = (shape == Shape::WallX2 && cell.x == 2)
            || (shape == Shape::FloorY0 && cell.y == 0)
            || (shape == Shape::WallXMinus2 && cell.x == -2);
        return solid ? CollisionFlags::Solid : CollisionFlags::Empty;
    }

    RaycastHit2D raycast(Ray2D, float) const noexcept override { return {}; }
};

FixedVec2 fv(float x, float y) {
    return {Fixed32::fromFloat(x), Fixed32::fromFloat(y)};
}

} // namespace

TEST_SUITE(DeterministicGrid2DTests)
    TEST_CASE(InvalidCellSizeRejectsMovement) {
        FixtureQuery query;
        DeterministicGrid2D grid(query, fv(0.0f, 0.0f), fv(0.0f, 1.0f));
        const FixedAabbMoveResult result = grid.moveAabb(
            fv(0.5f, 0.5f), fv(0.4f, 0.4f), fv(1.0f, 0.0f));
        CHECK(!grid.isValid());
        CHECK(!result.valid);
        CHECK(result.position == fv(0.5f, 0.5f));
    }

    TEST_CASE(FreeMovementAppliesExactFixedDelta) {
        FixtureQuery query;
        DeterministicGrid2D grid(query, fv(0.0f, 0.0f), fv(1.0f, 1.0f));
        const FixedAabbMoveResult result = grid.moveAabb(
            fv(0.5f, 1.5f), fv(0.25f, 0.25f), fv(1.0f, -0.5f));
        CHECK(result.valid);
        CHECK(!result.hitX);
        CHECK(!result.hitY);
        CHECK(result.position == fv(1.5f, 1.0f));
        CHECK(result.appliedDelta == fv(1.0f, -0.5f));
    }

    TEST_CASE(HorizontalSweepCannotTunnelThroughSolidColumn) {
        FixtureQuery query;
        query.shape = FixtureQuery::Shape::WallX2;
        DeterministicGrid2D grid(query, fv(0.0f, 0.0f), fv(1.0f, 1.0f));
        const FixedAabbMoveResult result = grid.moveAabb(
            fv(0.5f, 1.5f), fv(0.4f, 0.4f), fv(4.0f, 0.0f));
        CHECK(result.hitX);
        CHECK(!result.hitY);
        CHECK_INT_EQ(result.position.x.raw(), Fixed32::fromFloat(1.6f).raw());
        CHECK_INT_EQ(result.position.y.raw(), Fixed32::fromFloat(1.5f).raw());
    }

    TEST_CASE(VerticalSweepStopsOnTopOfSolidFloor) {
        FixtureQuery query;
        query.shape = FixtureQuery::Shape::FloorY0;
        DeterministicGrid2D grid(query, fv(0.0f, 0.0f), fv(1.0f, 1.0f));
        const FixedAabbMoveResult result = grid.moveAabb(
            fv(0.5f, 3.0f), fv(0.5f, 0.5f), fv(0.0f, -4.0f));
        CHECK(!result.hitX);
        CHECK(result.hitY);
        CHECK_INT_EQ(result.position.y.raw(), Fixed32::fromFloat(1.5f).raw());
    }

    TEST_CASE(ZeroPerpendicularExtentTestsCellAtGridBoundary) {
        FixtureQuery query;
        DeterministicGrid2D grid(query, fv(0.0f, 0.0f), fv(1.0f, 1.0f));
        query.shape = FixtureQuery::Shape::WallX2;
        const auto horizontal = grid.moveAabb(fv(0.5f, 1.0f), fv(0.25f, 0.0f), fv(4.0f, 0.0f));
        CHECK(horizontal.valid && horizontal.hitX);
        CHECK(horizontal.position == fv(1.75f, 1.0f));

        query.shape = FixtureQuery::Shape::FloorY0;
        const auto vertical = grid.moveAabb(fv(-1.0f, 3.0f), fv(0.0f, 0.25f), fv(0.0f, -4.0f));
        CHECK(vertical.valid && vertical.hitY);
        CHECK(vertical.position == fv(-1.0f, 1.25f));
    }

    TEST_CASE(NegativeCellSweepUsesFloorDivision) {
        FixtureQuery query;
        query.shape = FixtureQuery::Shape::WallXMinus2;
        DeterministicGrid2D grid(query, fv(0.0f, 0.0f), fv(1.0f, 1.0f));
        const FixedAabbMoveResult result = grid.moveAabb(
            fv(0.5f, 1.5f), fv(0.25f, 0.25f), fv(-4.0f, 0.0f));
        CHECK(result.hitX);
        CHECK_INT_EQ(result.position.x.raw(), Fixed32::fromFloat(-0.75f).raw());
    }
TEST_SUITE_END

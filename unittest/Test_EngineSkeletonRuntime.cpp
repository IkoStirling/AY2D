#include "AY2D/OrthographicCamera.h"
#include "AY2D/Sprite.h"
#include "AY2D/SpriteDrawCmd.h"
#include "AY2D/SpriteCulling.h"
#include "AY2D/Tilemap.h"
#include "AY2D/TilemapCollisionAdapter.h"
#include "AYTest.h"

#include <vector>

using namespace ayt::ay2d;

TEST_SUITE(EngineSkeletonRuntimeTests)

TEST_CASE(CellOriginIsSharedByWorldAccessAabbAndRaycast)
{
    Tilemap map;
    map.resizeGrid(2u, 2u, TileIdPackMode::Narrow16);
    map.tileWidth = 10u;
    map.tileHeight = 20u;
    map.cellOrigin = {100.0f, -50.0f};
    map.setTile(ayt::math::FVector2{105.0f, -40.0f}, 7u);
    map.tileCollisionFlags[7u] = CollisionFlags::Solid;
    CHECK_INT_EQ(map.getTile(TileCoord{0, 0}), 7u);
    CHECK_INT_EQ(map.getTile(ayt::math::FVector2{105.0f, -40.0f}), 7u);

    const ayt::math::FRectangle bounds = map.aabbOfCell(TileCoord{1, 1});
    CHECK_FLOAT_EQ(bounds.minX, 110.0f, 1e-6f);
    CHECK_FLOAT_EQ(bounds.minY, -30.0f, 1e-6f);
    CHECK_FLOAT_EQ(bounds.maxX, 120.0f, 1e-6f);
    CHECK_FLOAT_EQ(bounds.maxY, -10.0f, 1e-6f);

    TilemapCollisionQueryAdapter query(map);
    Ray2D ray;
    ray.origin = {95.0f, -40.0f};
    ray.direction = {1.0f, 0.0f};
    const RaycastHit2D hit = query.raycast(ray, 100.0f);
    CHECK_TRUE(hit.hit);
    CHECK_INT_EQ(hit.cell.x, 0);
    CHECK_INT_EQ(hit.cell.y, 0);
    CHECK_FLOAT_EQ(hit.point.x, 100.0f, 1e-6f);
    CHECK_FLOAT_EQ(hit.normal.x, -1.0f, 1e-6f);
    CHECK_FLOAT_EQ(hit.normal.y, 0.0f, 1e-6f);
}

TEST_CASE(RaycastMaskContinuesPastNonMatchingTile)
{
    Tilemap map;
    map.resizeGrid(3u, 1u, TileIdPackMode::Narrow16);
    map.tileWidth = 10u;
    map.tileHeight = 10u;
    map.setTile(TileCoord{0, 0}, 1u);
    map.setTile(TileCoord{1, 0}, 2u);
    map.tileCollisionFlags[1u] = CollisionFlags::Hazard;
    map.tileCollisionFlags[2u] = CollisionFlags::Solid;
    TilemapCollisionQueryAdapter query(map);

    Ray2D ray;
    ray.origin = {5.0f, 5.0f};
    ray.direction = {1.0f, 0.0f};
    const RaycastHit2D hit = query.raycast(ray, 100.0f,
                                           CollisionFlags::Solid);
    CHECK_TRUE(hit.hit);
    CHECK_INT_EQ(hit.cell.x, 1);
    CHECK(hit.flags == CollisionFlags::Solid);
    CHECK_FLOAT_EQ(hit.t, 5.0f, 1e-6f);
    CHECK_FLOAT_EQ(hit.normal.x, -1.0f, 1e-6f);
}

TEST_CASE(SpriteCullingUsesFullAffineExtent)
{
    OrthographicCamera camera;
    camera.positionX = 0.0f;
    camera.positionY = 0.0f;
    camera.viewSize = 4.0f;
    camera.viewport.widthPx = 400u;
    camera.viewport.heightPx = 400u;

    Sprite sprite;
    sprite.worldMatrix = ayt::math::Float3x3::identity();
    sprite.worldMatrix.m[0] = 0.0f;
    sprite.worldMatrix.m[3] = -4.0f;
    sprite.worldMatrix.m[6] = 3.4f;
    sprite.worldMatrix.m[7] = 0.0f;
    std::vector<SpriteDrawCmd> draws;
    buildSpriteScene({sprite}, camera, draws);
    CHECK_INT_EQ(static_cast<uint32_t>(draws.size()), 1u);
}

TEST_SUITE_END

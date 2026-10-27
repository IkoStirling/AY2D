#include <AY2D/SpriteDepthSort2D.h>
#include <AYTest.h>

#include <limits>

using ayt::ay2d::SpriteDepthSort2D;
using ayt::ay2d::spriteDepthSortingKey2D;

TEST_SUITE(SpriteDepthSort2DTests)

TEST_CASE(foot_anchors_draw_nearer_actors_later_within_one_layer) {
    SpriteDepthSort2D settings;
    std::int32_t far = -1, middle = -1, near = -1;
    CHECK(spriteDepthSortingKey2D(settings, 0.0, 2.0, far));
    CHECK(spriteDepthSortingKey2D(settings, 0.0, 0.0, middle));
    CHECK(spriteDepthSortingKey2D(settings, 0.0, -2.0, near));
    CHECK(far < middle);
    CHECK(middle < near);
    CHECK(middle == 0x800000);
    CHECK(near - middle == 32);
    settings.backAxisX = 2.0;
    settings.backAxisY = 0.0;
    CHECK(spriteDepthSortingKey2D(settings, 2.0, 0.0, far));
    CHECK(spriteDepthSortingKey2D(settings, -2.0, 0.0, near));
    CHECK(far < near);
}

TEST_CASE(invalid_or_out_of_range_depth_preserves_output) {
    SpriteDepthSort2D settings;
    std::int32_t key = 42;
    CHECK_FALSE(spriteDepthSortingKey2D(
        settings, std::numeric_limits<double>::infinity(), 0.0, key));
    CHECK(key == 42);
    CHECK_FALSE(spriteDepthSortingKey2D(settings, 0.0, 600000.0, key));
    CHECK(key == 42);
    settings.backAxisX = settings.backAxisY = 0.0;
    CHECK_FALSE(spriteDepthSortingKey2D(settings, 0.0, 0.0, key));
    CHECK(key == 42);
    settings.backAxisY = 1.0;
    settings.worldUnitsPerStep = 0.0;
    CHECK_FALSE(spriteDepthSortingKey2D(settings, 0.0, 0.0, key));
    CHECK(key == 42);
}

TEST_SUITE_END

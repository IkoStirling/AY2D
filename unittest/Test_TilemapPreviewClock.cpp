#include <AYTest.h>

#include "../demo/editor/TilemapPreviewClock.h"

#include <limits>

using ayt::ay2d::editor::TilemapPreviewClock;

TEST_SUITE(TilemapPreviewClockSuite)

TEST_CASE(SubMillisecondEditorFramesAreRetained)
{
    TilemapPreviewClock clock;
    CHECK_FALSE(clock.advance(0.0006f));
    CHECK_INT_EQ(clock.elapsedMs(), 0u);
    CHECK_TRUE(clock.advance(0.0006f));
    CHECK_INT_EQ(clock.elapsedMs(), 1u);
    CHECK_FALSE(clock.advance(0.0006f));
    CHECK_TRUE(clock.advance(0.0006f));
    CHECK_INT_EQ(clock.elapsedMs(), 2u);
}

TEST_CASE(SixtyShortFramesKeepTheirFractionalTime)
{
    TilemapPreviewClock clock;
    for (int frame = 0; frame < 60; ++frame)
        clock.advance(0.016666f);
    CHECK_INT_EQ(clock.elapsedMs(), 999u);
    CHECK_TRUE(clock.advance(0.0001f));
    CHECK_INT_EQ(clock.elapsedMs(), 1000u);
}

TEST_CASE(InvalidAndHugeFrameDurationsDoNotWrap)
{
    TilemapPreviewClock clock;
    CHECK_FALSE(clock.advance(0.0f));
    CHECK_FALSE(clock.advance(-1.0f));
    CHECK_FALSE(clock.advance(std::numeric_limits<float>::quiet_NaN()));
    CHECK_FALSE(clock.advance(std::numeric_limits<float>::infinity()));
    CHECK_INT_EQ(clock.elapsedMs(), 0u);
    CHECK_TRUE(clock.advance(1.0e20f));
    CHECK_TRUE(clock.elapsedMs() == std::numeric_limits<uint64_t>::max());
    CHECK_FALSE(clock.advance(1.0f));
}

TEST_SUITE_END

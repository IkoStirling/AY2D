#include <AY2DEditor/SpriteAnimationAuthoringModel.h>

#include <AYTest.h>

using ayt::ay2d::editor::SpriteAnimationAuthoringModel;
using ayt::ay2d::editor::SpriteAnimationDraft;
using ayt::ay2d::editor::SpriteAnimationPlaybackMode;

TEST_SUITE(SpriteAnimationAuthoringTests)

TEST_CASE(NormalizesGridAndSelection)
{
    SpriteAnimationAuthoringModel model;
    SpriteAnimationDraft draft;
    draft.columns = 4;
    draft.rows = 2;
    draft.firstFrame = 99;
    draft.frameCount = 99;
    draft.frameDurationMs = 0;
    model.setDraft(draft);

    CHECK_INT_EQ(8u, model.cellCount());
    CHECK_INT_EQ(7u, model.draft().firstFrame);
    CHECK_INT_EQ(1u, model.draft().frameCount);
    CHECK_INT_EQ(1u, model.draft().frameDurationMs);

    model.selectRange(6u, 2u);
    CHECK_INT_EQ(2u, model.draft().firstFrame);
    CHECK_INT_EQ(5u, model.draft().frameCount);
    CHECK_INT_EQ(6u, model.selectedLastFrame());
}

TEST_CASE(CellCoordinatesUseTopLeftRowMajorOrder)
{
    SpriteAnimationAuthoringModel model;
    model.setSheetSize(400u, 200u);
    model.setGrid(4u, 2u);

    CHECK_INT_EQ(0u, model.cellAtPixel(1.0f, 1.0f));
    CHECK_INT_EQ(3u, model.cellAtPixel(399.0f, 1.0f));
    CHECK_INT_EQ(4u, model.cellAtPixel(1.0f, 199.0f));
    CHECK_INT_EQ(7u, model.cellAtPixel(399.0f, 199.0f));

    const auto rect = model.cellRect(5u);
    CHECK_FLOAT_EQ(0.25f, rect.minU, 0.0001f);
    CHECK_FLOAT_EQ(0.5f, rect.minV, 0.0001f);
    CHECK_FLOAT_EQ(0.5f, rect.maxU, 0.0001f);
    CHECK_FLOAT_EQ(1.0f, rect.maxV, 0.0001f);
}

TEST_CASE(LoopPlaybackConsumesLargeTicksDeterministically)
{
    SpriteAnimationAuthoringModel model;
    SpriteAnimationDraft draft;
    draft.columns = 8;
    draft.rows = 1;
    draft.firstFrame = 2;
    draft.frameCount = 4;
    draft.frameDurationMs = 100;
    draft.playbackMode = SpriteAnimationPlaybackMode::Loop;
    model.setDraft(draft);

    model.tick(650000u);
    CHECK_INT_EQ(2u, model.currentFrameOffset());
    CHECK_INT_EQ(4u, model.currentCell());
    model.tick(50000u);
    CHECK_INT_EQ(3u, model.currentFrameOffset());
    CHECK_INT_EQ(5u, model.currentCell());
}

TEST_CASE(OncePlaybackStopsAndPlayRestarts)
{
    SpriteAnimationAuthoringModel model;
    SpriteAnimationDraft draft;
    draft.columns = 3;
    draft.rows = 1;
    draft.frameCount = 3;
    draft.frameDurationMs = 20;
    draft.playbackMode = SpriteAnimationPlaybackMode::Once;
    model.setDraft(draft);

    model.tick(100000u);
    CHECK_INT_EQ(2u, model.currentFrameOffset());
    CHECK_TRUE(model.isFinished());
    CHECK_FALSE(model.isPlaying());

    model.play();
    CHECK_INT_EQ(0u, model.currentFrameOffset());
    CHECK_FALSE(model.isFinished());
    CHECK_TRUE(model.isPlaying());
}

TEST_CASE(ManualTransportPausesAndClampsScrubbing)
{
    SpriteAnimationAuthoringModel model;
    SpriteAnimationDraft draft;
    draft.columns = 5;
    draft.frameCount = 4;
    model.setDraft(draft);

    model.stepBackward();
    CHECK_INT_EQ(3u, model.currentFrameOffset());
    CHECK_FALSE(model.isPlaying());
    model.stepForward();
    CHECK_INT_EQ(0u, model.currentFrameOffset());
    model.scrubToOffset(100u);
    CHECK_INT_EQ(3u, model.currentFrameOffset());
    model.stop();
    CHECK_INT_EQ(0u, model.currentFrameOffset());
}

TEST_SUITE_END

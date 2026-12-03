#include <AY2DEditor/SpriteAnimationAuthoringModel.h>

#include <AYTest.h>
#include <limits>
#include <vector>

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

TEST_CASE(SingleFrameOnceFinishesAfterItsDuration)
{
    SpriteAnimationAuthoringModel model;
    SpriteAnimationDraft draft;
    draft.columns = 2;
    draft.firstFrame = 1;
    draft.frameCount = 1;
    draft.frameDurationMs = 100;
    draft.playbackMode = SpriteAnimationPlaybackMode::Once;
    model.setDraft(draft);

    model.tick(99000);
    CHECK_TRUE(model.isPlaying());
    CHECK_FALSE(model.isFinished());
    CHECK_INT_EQ(1u, model.currentCell());
    model.tick(1000);
    CHECK_FALSE(model.isPlaying());
    CHECK_TRUE(model.isFinished());
    CHECK_INT_EQ(1u, model.currentCell());

    model.play();
    CHECK_TRUE(model.isPlaying());
    CHECK_FALSE(model.isFinished());
    model.tick(100000);
    CHECK_TRUE(model.isFinished());
    model.setPlaybackMode(SpriteAnimationPlaybackMode::Loop);
    model.play();
    model.tick(1000000);
    CHECK_TRUE(model.isPlaying());
    CHECK_FALSE(model.isFinished());
    CHECK_INT_EQ(1u, model.currentCell());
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

TEST_CASE(TrailingTransparencyTrimsOnlyTheEndOfAShortRow)
{
    SpriteAnimationAuthoringModel model;
    SpriteAnimationDraft draft;
    draft.columns = 24;
    draft.rows = 4;
    draft.firstFrame = 72;
    draft.frameCount = 24;
    draft.frameDurationMs = 100;
    model.setDraft(draft);
    model.setSheetSize(48, 8);
    // Nonzero RGB with zero alpha is still empty. Leading/interior blank
    // cells 72 and 74 must remain; even alpha=1 at a cell's last pixel counts.
    std::vector<uint8_t> pixels(48u * 8u * 4u, 255u);
    for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 0;
    pixels[(7u * 48u + 3u) * 4u + 3u] = 255; // cell 73
    pixels[(7u * 48u + 7u) * 4u + 3u] = 1;   // cell 75
    const auto result = model.trimTrailingEmptyFrames(pixels);
    CHECK_TRUE(result.available);
    CHECK_FALSE(result.allEmpty);
    CHECK_INT_EQ(20u, result.trimmedFrames);
    CHECK_INT_EQ(24u, model.draft().frameCount);
    CHECK_INT_EQ(4u, model.previewFrameCount());
    CHECK_INT_EQ(75u, model.selectedLastFrame());
    model.tick(500000);
    CHECK_INT_EQ(1u, model.currentFrameOffset());
    model.scrubToOffset(99);
    CHECK_INT_EQ(75u, model.currentCell());
    model.stepForward();
    CHECK_INT_EQ(72u, model.currentCell());
    model.stepBackward();
    CHECK_INT_EQ(75u, model.currentCell());
    model.setPlaybackMode(SpriteAnimationPlaybackMode::Once);
    model.play();
    model.tick(500000);
    CHECK_TRUE(model.isFinished());
    CHECK_INT_EQ(75u, model.currentCell());
    model.clearTrailingEmptyTrim();
    CHECK_INT_EQ(24u, model.previewFrameCount());
    CHECK_INT_EQ(95u, model.selectedLastFrame());
}

TEST_CASE(RowNavigationSelectsWholeRowsAndWraps)
{
    SpriteAnimationAuthoringModel model;
    SpriteAnimationDraft draft;
    draft.columns = 24;
    draft.rows = 4;
    draft.firstFrame = 3;
    draft.frameCount = 2;
    draft.frameDurationMs = 80;
    draft.playbackMode = SpriteAnimationPlaybackMode::Once;
    model.setDraft(draft);
    model.selectAdjacentRow(-1);
    CHECK_INT_EQ(72u, model.draft().firstFrame);
    CHECK_INT_EQ(24u, model.draft().frameCount);
    CHECK_INT_EQ(80u, model.draft().frameDurationMs);
    CHECK_TRUE(model.draft().playbackMode == SpriteAnimationPlaybackMode::Once);
    model.selectAdjacentRow(1);
    CHECK_INT_EQ(0u, model.draft().firstFrame);
    model.selectRange(28, 30);
    model.selectAdjacentRow(0);
    CHECK_INT_EQ(24u, model.draft().firstFrame);
    CHECK_INT_EQ(24u, model.previewFrameCount());
    model.setGrid(24, 1);
    model.selectAdjacentRow(-1);
    CHECK_INT_EQ(0u, model.draft().firstFrame);
}

TEST_CASE(EmptyOrUnavailablePixelsDoNotDiscardTheRequestedRange)
{
    SpriteAnimationAuthoringModel model;
    model.setGrid(4, 2);
    model.selectRange(4, 7);
    model.setSheetSize(8, 4);
    std::vector<uint8_t> pixels(8u * 4u * 4u, 0u);
    auto result = model.trimTrailingEmptyFrames(pixels);
    CHECK_TRUE(result.available);
    CHECK_TRUE(result.allEmpty);
    CHECK_INT_EQ(4u, model.previewFrameCount());
    pixels.pop_back();
    CHECK_FALSE(model.trimTrailingEmptyFrames(pixels).available);
    model.setSheetSize(9, 4);
    pixels.resize(9u * 4u * 4u);
    CHECK_TRUE(model.trimTrailingEmptyFrames(pixels).available);
    model.setSheetSize(3, 4);
    CHECK_FALSE(model.trimTrailingEmptyFrames(pixels).available);
    model.setSheetSize((std::numeric_limits<uint32_t>::max)(),
                       (std::numeric_limits<uint32_t>::max)());
    CHECK_FALSE(model.trimTrailingEmptyFrames({}).available);
    CHECK_INT_EQ(4u, model.draft().frameCount);
}

TEST_CASE(CrossRowSelectionDoesNotRemoveBlankCellsBetweenVisibleFrames)
{
    SpriteAnimationAuthoringModel model;
    model.setGrid(4, 2);
    model.setSheetSize(4, 2);
    model.selectRange(0, 7);
    std::vector<uint8_t> pixels(32, 0);
    pixels[3] = 255;
    pixels[4u * 5u + 3u] = 255;
    CHECK_INT_EQ(2u, model.trimTrailingEmptyFrames(pixels).trimmedFrames);
    CHECK_INT_EQ(6u, model.previewFrameCount());
    model.selectRange(0, 7);
    CHECK_INT_EQ(8u, model.previewFrameCount());
}

TEST_CASE(FractionalGridTrimsTheShortFourthRowOfA736PixelSheet)
{
    SpriteAnimationAuthoringModel model;
    model.setGrid(24, 4);
    model.setSheetSize(736, 128);
    model.selectRange(72, 95);
    std::vector<uint8_t> pixels(736u * 128u * 4u, 0u);
    pixels[(120u * 736u + 120u) * 4u + 3u] = 255;
    auto result = model.trimTrailingEmptyFrames(pixels);
    CHECK_TRUE(result.available);
    CHECK_INT_EQ(20u, result.trimmedFrames);
    CHECK_INT_EQ(4u, model.previewFrameCount());
    model.setGrid(23, 4); // same sheet's native 32x32 grid
    model.selectAdjacentRow(0);
    result = model.trimTrailingEmptyFrames(pixels);
    CHECK_INT_EQ(69u, model.draft().firstFrame);
    CHECK_INT_EQ(19u, result.trimmedFrames);
    CHECK_INT_EQ(4u, model.previewFrameCount());
}

TEST_CASE(FractionalBoundariesAssignEveryTexelCenterToOneCell)
{
    SpriteAnimationAuthoringModel model;
    model.setGrid(4, 2);
    model.setSheetSize(9, 5);
    std::vector<uint8_t> pixels(9u * 5u * 4u, 0u);
    // x=6 center lies before boundary 6.75, so belongs to column 2, not 3.
    // y=2 center is exactly the row boundary and belongs to the next row.
    pixels[(2u * 9u + 6u) * 4u + 3u] = 1;
    model.selectRange(4, 7);
    CHECK_INT_EQ(1u, model.trimTrailingEmptyFrames(pixels).trimmedFrames);
    model.selectRange(0, 3);
    CHECK_TRUE(model.trimTrailingEmptyFrames(pixels).allEmpty);
}

TEST_SUITE_END

#include <AY2DEditor/TilemapDocument.h>
#include <AY2DEditor/TilemapEditorModel.h>
#include <AY2DEditor/Viewport2DModel.h>
#include <AYTest.h>

#include <cstdio>
#include <string>

using namespace ayt::ay2d::editor;

TEST_SUITE(TilemapEditorCoreTests)

TEST_CASE(ViewportRoundTripPanAndAnchorZoom)
{
    Viewport2DModel viewport;
    viewport.setViewport(800u, 400u);
    viewport.setCamera({10.0f, 20.0f}, 200.0f);
    viewport.setGrid(32.0f, 16.0f, {-16.0f, -8.0f});

    const ayt::math::FVector2 screen{700.0f, 100.0f};
    const ayt::math::FVector2 world = viewport.screenToWorld(screen);
    const ayt::math::FVector2 roundTrip = viewport.worldToScreen(world);
    CHECK_FLOAT_EQ(roundTrip.x, screen.x, 1e-5f);
    CHECK_FLOAT_EQ(roundTrip.y, screen.y, 1e-5f);
    const TileCell expectedCell{1, 2};
    CHECK_TRUE(viewport.worldToCell({17.0f, 25.0f}) == expectedCell);

    const ayt::math::FVector2 before = viewport.screenToWorld(screen);
    viewport.zoomAt(2.0f, screen);
    const ayt::math::FVector2 after = viewport.screenToWorld(screen);
    CHECK_FLOAT_EQ(after.x, before.x, 1e-5f);
    CHECK_FLOAT_EQ(after.y, before.y, 1e-5f);
}

TEST_CASE(DocumentResizePreservesOverlapAndMetadata)
{
    TilemapDocument document;
    CHECK_TRUE(document.create(2u, 2u, 16u, 16u, 0u));
    CHECK_TRUE(document.paint(1u, 1u, 7u));
    CHECK_TRUE(document.setCollisionFlags(7u, 0x11u));
    CHECK_TRUE(document.setAnimation(7u, {{8u, 100u}, {9u, 120u}}));
    CHECK_TRUE(document.resize(3u, 1u, 32u, 24u, 2u));
    CHECK_INT_EQ(document.cols(), 3u);
    CHECK_INT_EQ(document.rows(), 1u);
    CHECK_INT_EQ(document.tileAt(0u, 0u), 0u);
    CHECK_INT_EQ(document.tileAt(2u, 0u), 2u);
    CHECK_INT_EQ(document.collisionFlagsFor(7u), 0x11u);
    CHECK_INT_EQ(static_cast<uint32_t>(document.animations().at(7u).size()), 2u);
}

TEST_CASE(ModelGroupsStrokeUndoRedoAndTracksSavedRevision)
{
    const char* path = "ay2d_editor_core.aytilemap.json";
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(4u, 2u, 16u, 16u, 0u));
    CHECK_TRUE(model.save(path));
    CHECK_FALSE(model.dirty());

    model.setSelectedTileId(5u);
    model.beginGesture();
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_TRUE(model.applyAt(1u, 0u));
    CHECK_TRUE(model.endGesture());
    CHECK_TRUE(model.dirty());
    CHECK_INT_EQ(model.document().tileAt(1u, 0u), 5u);

    CHECK_TRUE(model.undo());
    CHECK_FALSE(model.dirty());
    CHECK_INT_EQ(model.document().tileAt(0u, 0u), 0u);
    CHECK_INT_EQ(model.document().tileAt(1u, 0u), 0u);
    CHECK_TRUE(model.redo());
    CHECK_TRUE(model.dirty());
    CHECK_INT_EQ(model.document().tileAt(1u, 0u), 5u);

    std::remove(path);
}

TEST_CASE(ModelFillEraserAndMetadataAreUndoable)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(3u, 2u, 16u, 16u, 0u));
    model.setSelectedTileId(4u);
    model.setTool(PaintTool::FloodFill);
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_INT_EQ(model.document().tileAt(2u, 1u), 4u);

    model.setTool(PaintTool::Eraser);
    CHECK_TRUE(model.applyAt(2u, 1u));
    CHECK_INT_EQ(model.document().tileAt(2u, 1u), 0u);
    CHECK_TRUE(model.setCollisionFlags(4u, 3u));
    CHECK_INT_EQ(model.document().collisionFlagsFor(4u), 3u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().collisionFlagsFor(4u), 0u);
}

TEST_SUITE_END

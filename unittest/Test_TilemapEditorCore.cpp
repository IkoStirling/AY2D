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

TEST_CASE(DocumentRectanglePaintNormalizesAndClipsBounds)
{
    TilemapDocument document;
    CHECK_TRUE(document.create(4u, 3u, 16u, 16u, 0u));
    CHECK_INT_EQ(document.paintRect(2u, 2u, 1u, 1u, 7u), 4u);
    CHECK_INT_EQ(document.tileAt(1u, 1u), 7u);
    CHECK_INT_EQ(document.tileAt(2u, 2u), 7u);
    CHECK_INT_EQ(document.tileAt(0u, 0u), 0u);
    CHECK_INT_EQ(document.paintRect(3u, 1u, 99u, 9u, 5u), 2u);
    CHECK_INT_EQ(document.tileAt(3u, 1u), 5u);
    CHECK_INT_EQ(document.tileAt(3u, 2u), 5u);
    CHECK_INT_EQ(document.paintRect(8u, 8u, 9u, 9u, 2u), 0u);
}

TEST_CASE(ModelRectangleIsOneUndoableGesture)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(5u, 4u, 16u, 16u, 0u));
    model.setSelectedTileId(9u);
    model.setTool(PaintTool::Rectangle);
    model.beginGesture();
    CHECK_TRUE(model.applyRectangle(1u, 1u, 3u, 2u));
    CHECK_TRUE(model.endGesture());
    CHECK_INT_EQ(model.document().tileAt(1u, 1u), 9u);
    CHECK_INT_EQ(model.document().tileAt(3u, 2u), 9u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().tileAt(1u, 1u), 0u);
    CHECK_INT_EQ(model.document().tileAt(3u, 2u), 0u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().tileAt(3u, 2u), 9u);
}

TEST_CASE(DocumentLayersKeepIndependentTileDataAndOrder)
{
    TilemapDocument document;
    CHECK_TRUE(document.create(3u, 2u, 16u, 16u, 0u));
    CHECK_TRUE(document.paint(1u, 1u, 4u));
    CHECK_TRUE(document.addLayer("Objects"));
    CHECK_INT_EQ(document.layerCount(), 2u);
    CHECK_INT_EQ(document.activeLayerIndex(), 1u);
    CHECK_TRUE(document.paint(1u, 1u, 8u));
    CHECK_INT_EQ(document.tileAtLayer(0u, 1u, 1u), 4u);
    CHECK_INT_EQ(document.tileAtLayer(1u, 1u, 1u), 8u);
    CHECK_TRUE(document.moveLayer(1u, -1));
    CHECK_TRUE(document.layers()[0].name == "Objects");
    CHECK_INT_EQ(document.activeLayerIndex(), 0u);
    CHECK_TRUE(document.setLayerVisible(0u, false));
    CHECK_FALSE(document.layers()[0].visible);
    CHECK_TRUE(document.removeLayer(1u));
    CHECK_FALSE(document.removeLayer(0u));
}

TEST_CASE(ModelLayerEditsAreUndoable)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.addLayer("Decoration"));
    CHECK_INT_EQ(model.document().layerCount(), 2u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().layerCount(), 1u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().layerCount(), 2u);
}

TEST_CASE(VirtualTileFoldersAndLayersRoundTrip)
{
    const char* path = "ay2d_editor_layers.aytilemap.json";
    TilemapDocument document;
    CHECK_TRUE(document.create(2u, 2u, 16u, 16u, 0u));
    CHECK_TRUE(document.addAssetFolder("Environment/Terrain"));
    CHECK_TRUE(document.ensureTileAsset(
        42u, "Grass", "Tiles/Environment/Terrain"));
    CHECK_TRUE(document.setTileAssetPreviewColor(42u, 0x55AA33FFu));
    CHECK_TRUE(document.setTileAssetTint(42u, 0x88BB66CCu));
    CHECK_TRUE(document.addLayer("Foreground"));
    CHECK_TRUE(document.paint(1u, 0u, 42u));
    CHECK_TRUE(document.save(path));

    TilemapDocument loaded;
    CHECK_TRUE(loaded.load(path));
    CHECK_INT_EQ(loaded.layerCount(), 2u);
    CHECK_TRUE(loaded.layers()[1].name == "Foreground");
    CHECK_INT_EQ(loaded.tileAtLayer(1u, 1u, 0u), 42u);
    const TileAssetEntry* asset = loaded.tileAsset(42u);
    CHECK_NOT_NULL(asset);
    CHECK_TRUE(asset->name == "Grass");
    CHECK_TRUE(asset->folder == "Tiles/Environment/Terrain");
    CHECK_INT_EQ(asset->previewRgba, 0x55AA33FFu);
    CHECK_INT_EQ(asset->tintRgba, 0x88BB66CCu);
    std::remove(path);
}

TEST_CASE(VirtualTileFolderParentsContainTheirDescendantAssets)
{
    CHECK_TRUE(TilemapDocument::assetFolderContains(
        "Tiles", "Tiles/Forest/Props"));
    CHECK_TRUE(TilemapDocument::assetFolderContains(
        "Tiles/Forest", "Tiles/Forest"));
    CHECK_TRUE(TilemapDocument::assetFolderContains(
        "Tiles/Forest", "Tiles/Forest/Props"));
    CHECK_FALSE(TilemapDocument::assetFolderContains(
        "Tiles/Forest", "Tiles/ForestNight"));
    CHECK_FALSE(TilemapDocument::assetFolderContains(
        "Tiles/Forest", "Tiles/Characters"));
}

TEST_CASE(ImportedAtlasTilesKeepSourceRectsAndRoundTrip)
{
    const char* path = "ay2d_editor_atlas.aytilemap.json";
    TilemapDocument document;
    CHECK_TRUE(document.create(2u, 2u, 16u, 16u, 0u));
    TileAtlasSource source;
    source.atlasId = 4u;
    source.name = "forest";
    source.sourcePath = "D:/Assets/forest.png";
    source.imageWidth = 64u;
    source.imageHeight = 32u;
    source.tileWidth = 16u;
    source.tileHeight = 16u;
    source.columns = 4u;
    source.rows = 2u;
    CHECK_TRUE(document.importTileAtlas(source, "Tiles/Forest", {
        {20u, "Grass", 0u, 0u, 16u, 16u, 0x338844ffu},
        {21u, "Rock", 48u, 16u, 16u, 16u, 0x777777ffu}}));
    CHECK_NOT_NULL(document.tileAtlas(4u));
    CHECK_INT_EQ(document.tileAssets().at(20u).atlasId, 4u);
    CHECK_INT_EQ(document.tileAssets().at(21u).sourceX, 48u);
    CHECK_TRUE(document.save(path));

    TilemapDocument loaded;
    CHECK_TRUE(loaded.load(path));
    const TileAtlasSource* atlas = loaded.tileAtlas(4u);
    CHECK_NOT_NULL(atlas);
    CHECK_TRUE(atlas->sourcePath == "D:/Assets/forest.png");
    const TileAssetEntry* rock = loaded.tileAsset(21u);
    CHECK_NOT_NULL(rock);
    CHECK_INT_EQ(rock->atlasId, 4u);
    CHECK_INT_EQ(rock->sourceY, 16u);
    CHECK_INT_EQ(rock->sourceWidth, 16u);
    std::remove(path);
}

TEST_CASE(AtlasImportIsAtomicValidatedAndUndoable)
{
    TileAtlasSource source;
    source.atlasId = 1u;
    source.name = "sheet";
    source.sourcePath = "sheet.png";
    source.imageWidth = 32u;
    source.imageHeight = 16u;
    source.tileWidth = 16u;
    source.tileHeight = 16u;
    source.columns = 2u;
    source.rows = 1u;

    TilemapDocument document;
    CHECK_TRUE(document.create(1u, 1u, 16u, 16u, 0u));
    CHECK_FALSE(document.importTileAtlas(source, "Tiles", {
        {2u, "Outside", 24u, 0u, 16u, 16u, 0u}}));
    CHECK_NULL(document.tileAtlas(1u));
    CHECK_NULL(document.tileAsset(2u));

    TilemapEditorModel model;
    CHECK_TRUE(model.importTileAtlas(source, "Tiles/Sheet", {
        {2u, "Left", 0u, 0u, 16u, 16u, 0x112233ffu},
        {3u, "Right", 16u, 0u, 16u, 16u, 0x445566ffu}}));
    CHECK_NOT_NULL(model.document().tileAtlas(1u));
    CHECK_NOT_NULL(model.document().tileAsset(3u));
    CHECK_TRUE(model.undo());
    CHECK_NULL(model.document().tileAtlas(1u));
    CHECK_NULL(model.document().tileAsset(3u));
    CHECK_TRUE(model.redo());
    CHECK_NOT_NULL(model.document().tileAtlas(1u));
    CHECK_INT_EQ(model.document().tileAsset(2u)->sourceWidth, 16u);
}

TEST_CASE(AutoTileTerrainRecomputesEditedCellAndNeighbors)
{
    TilemapDocument document;
    CHECK_TRUE(document.create(3u, 3u, 16u, 16u, 0u));
    TerrainDefinition grass;
    grass.terrainId = 1u;
    grass.name = "Grass";
    grass.fallbackTileId = 10u;
    grass.rules = {
        {0u, 0u, 99u},
        {TerrainNeighbor_North, TerrainNeighbor_North, 11u},
        {TerrainNeighbor_South, TerrainNeighbor_South, 12u},
        {0xffu, 0u, 13u},
    };
    CHECK_TRUE(document.setTerrainDefinition(grass));

    CHECK_TRUE(document.paintTerrain(1u, 1u, 1u));
    CHECK_INT_EQ(document.tileAt(1u, 1u), 13u);
    CHECK_INT_EQ(document.terrainAt(1u, 1u), 1u);
    CHECK_TRUE(document.paintTerrain(1u, 0u, 1u));
    CHECK_INT_EQ(document.tileAt(1u, 1u), 11u);
    CHECK_INT_EQ(document.tileAt(1u, 0u), 12u);
    CHECK_TRUE((document.terrainNeighborMask(0u, 1u, 1u)
                & TerrainNeighbor_North) != 0u);

    CHECK_TRUE(document.paint(1u, 0u, 0u));
    CHECK_INT_EQ(document.terrainAt(1u, 0u), 0u);
    CHECK_INT_EQ(document.tileAt(1u, 1u), 13u);

    grass.fallbackTileId = 14u;
    grass.rules.clear();
    CHECK_TRUE(document.setTerrainDefinition(grass));
    CHECK_INT_EQ(document.tileAt(1u, 1u), 14u);
    CHECK_TRUE(document.paintTerrain(1u, 0u, 1u));
    CHECK_INT_EQ(document.tileAt(1u, 0u), 14u);
    CHECK_TRUE(document.removeTerrainDefinition(1u));
    CHECK_INT_EQ(document.terrainAt(1u, 0u), 0u);
    CHECK_INT_EQ(document.terrainAt(1u, 1u), 0u);
    CHECK_INT_EQ(document.tileAt(1u, 1u), 14u);
}

TEST_CASE(ModelGroupsAutoTileStrokeIntoOneUndoEntry)
{
    TilemapEditorModel model;
    TerrainDefinition water;
    water.terrainId = 7u;
    water.name = "Water";
    water.fallbackTileId = 20u;
    water.rules = {{0xffu, TerrainNeighbor_East, 21u}};
    CHECK_TRUE(model.setTerrainDefinition(water));
    model.setSelectedTerrainId(7u);
    model.setTool(PaintTool::Terrain);
    model.beginGesture();
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_TRUE(model.applyAt(1u, 0u));
    CHECK_TRUE(model.endGesture());
    CHECK_INT_EQ(model.document().terrainAt(0u, 0u), 7u);
    CHECK_INT_EQ(model.document().terrainAt(1u, 0u), 7u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().terrainAt(0u, 0u), 0u);
    CHECK_INT_EQ(model.document().terrainAt(1u, 0u), 0u);
    CHECK_NOT_NULL(model.document().terrainDefinition(7u));
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().terrainAt(1u, 0u), 7u);
}

TEST_CASE(AutoTileTerrainRulesAndProvenanceRoundTrip)
{
    const char* path = "ay2d_editor_terrain.aytilemap.json";
    TilemapDocument document;
    CHECK_TRUE(document.create(2u, 2u, 16u, 16u, 0u));
    TerrainDefinition terrain;
    terrain.terrainId = 3u;
    terrain.name = "Cliff";
    terrain.fallbackTileId = 30u;
    terrain.rules = {
        {0xffu, 0u, 31u},
        {TerrainNeighbor_West, TerrainNeighbor_West, 32u}};
    CHECK_TRUE(document.setTerrainDefinition(terrain));
    CHECK_TRUE(document.paintTerrain(0u, 0u, 3u));
    CHECK_TRUE(document.paintTerrain(1u, 0u, 3u));
    CHECK_TRUE(document.save(path));

    TilemapDocument loaded;
    CHECK_TRUE(loaded.load(path));
    const TerrainDefinition* restored = loaded.terrainDefinition(3u);
    CHECK_NOT_NULL(restored);
    CHECK_TRUE(restored->name == "Cliff");
    CHECK_INT_EQ(restored->rules.size(), 2u);
    CHECK_INT_EQ(loaded.terrainAtLayer(0u, 0u, 0u), 3u);
    CHECK_INT_EQ(loaded.terrainAtLayer(0u, 1u, 0u), 3u);
    CHECK_INT_EQ(loaded.tileAtLayer(0u, 1u, 0u), 32u);
    std::remove(path);
}

TEST_CASE(ModelReportsDirtyDuringAnOpenGesture)
{
    const char* path = "ay2d_open_gesture.aytilemap.json";
    TilemapEditorModel model;
    CHECK_TRUE(model.save(path));
    CHECK_FALSE(model.dirty());
    model.setSelectedTileId(9u);
    model.beginGesture();
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_TRUE(model.dirty());
    model.cancelGesture();
    CHECK_FALSE(model.dirty());
    std::remove(path);
}

TEST_CASE(FloodFillSameResolvedTileClearsTerrainProvenance)
{
    TilemapDocument document;
    CHECK_TRUE(document.create(2u, 1u, 16u, 16u, 0u));
    TerrainDefinition terrain;
    terrain.terrainId = 3u;
    terrain.name = "Grass";
    terrain.fallbackTileId = 10u;
    CHECK_TRUE(document.setTerrainDefinition(terrain));
    CHECK_TRUE(document.paintTerrain(0u, 0u, 3u));
    CHECK_INT_EQ(document.tileAt(0u, 0u), 10u);
    CHECK(document.floodFill(0u, 0u, 10u) > 0u);
    CHECK_INT_EQ(document.terrainAt(0u, 0u), 0u);
    CHECK_INT_EQ(document.tileAt(0u, 0u), 10u);
}

TEST_CASE(LayerIdentitySurvivesStructuralUndoRedo)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.addLayer("Objects"));
    CHECK_TRUE(model.addLayer("Foreground"));
    CHECK_TRUE(model.setActiveLayer(1u));
    CHECK_TRUE(model.moveLayer(1u, -1));
    CHECK_INT_EQ(model.document().activeLayerIndex(), 0u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().activeLayerIndex(), 1u);
    CHECK_TRUE(model.document().layers()[1].name == "Objects");
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().activeLayerIndex(), 0u);
    CHECK_TRUE(model.document().layers()[0].name == "Objects");
}

TEST_CASE(DocumentRejectsOversizedMapAndAtlasGrid)
{
    TilemapDocument document;
    CHECK_FALSE(document.create(4097u, 1024u, 16u, 16u, 0u));

    CHECK_TRUE(document.create(1u, 1u, 16u, 16u, 0u));
    TileAtlasSource source;
    source.atlasId = 1u;
    source.name = "oversized";
    source.sourcePath = "oversized.png";
    source.imageWidth = 257u;
    source.imageHeight = 257u;
    source.tileWidth = 1u;
    source.tileHeight = 1u;
    source.columns = 257u;
    source.rows = 257u;
    CHECK_FALSE(document.importTileAtlas(source, "Tiles", {
        {2u, "Tile", 0u, 0u, 1u, 1u, 0u}}));
}

TEST_SUITE_END

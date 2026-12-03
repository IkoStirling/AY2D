#include <AY2DEditor/TilemapDocument.h>
#include <AY2DEditor/TileAtlasImportModel.h>
#include <AY2DEditor/TilemapEditorModel.h>
#include <AY2DEditor/TileRectOutline.h>
#include <AY2DEditor/TiledMapExchange.h>
#include <AY2DEditor/Viewport2DModel.h>
#include <AYTest.h>
#include <AYTestFixtures.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

using namespace ayt::ay2d::editor;

TEST_SUITE(TilemapEditorCoreTests)

TEST_CASE(TileSizeMatchesRuntimeLimitsAndLegacyFilesCanBeRepaired)
{
    ayt::test::ScratchDirectory scratch("runtime-tile-size");
    const auto output = (scratch.path() / "new.aytilemap.json").string();
    TilemapDocument document;
    CHECK_FALSE(document.create(2, 1, 65536, 16));
    CHECK_FALSE(document.create(2, 1, 16, 65536));
    CHECK(document.create(2, 1, 65535, 65535));
    CHECK_FALSE(document.resize(3, 1, 16, 65536, 0));
    CHECK_INT_EQ(2u, document.cols());
    CHECK_INT_EQ(65535u, document.tileHeight());
    CHECK(document.save(output));

    const auto legacy = (scratch.path() / "legacy.aytilemap.json").string();
    const std::string raw = R"({"cols":2,"rows":1,"tileWidth":65536,"tileHeight":16,"tiles":[44,2]})";
    {
        std::ofstream file(legacy, std::ios::binary);
        file << raw;
    }
    std::string error;
    CHECK(document.load(legacy, &error));
    CHECK_INT_EQ(65536u, document.tileWidth());
    CHECK_INT_EQ(44u, document.tileAt(0, 0));
    CHECK_FALSE(document.save({}, &error));
    CHECK(error.find("65535") != std::string::npos);
    {
        std::ifstream file(legacy, std::ios::binary);
        CHECK(std::string((std::istreambuf_iterator<char>(file)), {}) == raw);
    }
    CHECK(document.resize(2, 1, 32, 16, 0));
    CHECK(document.save({}, &error));
    TilemapDocument reopened;
    CHECK(reopened.load(legacy, &error));
    CHECK_INT_EQ(32u, reopened.tileWidth());
    CHECK_INT_EQ(44u, reopened.tileAt(0, 0));
}

TEST_CASE(SavingAnActiveGestureKeepsTheSavedHistoryCursor)
{
    ayt::test::ScratchDirectory scratch("active-tilemap-gesture");
    const auto path = (scratch.path() / "paint.aytilemap.json").string();
    TilemapEditorModel model;
    CHECK(model.newDocument(4, 4, 16, 16));
    CHECK(model.save(path));
    model.setSelectedTileId(19u);
    model.beginGesture();
    CHECK(model.applyAt(1, 1));
    CHECK(model.save(path));
    model.cancelGesture();
    CHECK(!model.dirty());
    CHECK(model.document().tileAt(1, 1) == 19u);

    CHECK(model.undo());
    CHECK(model.dirty());
    CHECK(model.document().tileAt(1, 1) == 0u);
    TilemapDocument onDisk;
    CHECK(onDisk.load(path));
    CHECK(onDisk.tileAt(1, 1) == 19u);
    CHECK(model.redo());
    CHECK(!model.dirty());
}

TEST_CASE(UndoRevalidatesTheSelectedTerrainBrush)
{
    TilemapEditorModel model;
    CHECK(model.newDocument(4, 4, 16, 16));
    TerrainDefinition existing;
    existing.terrainId = 3;
    existing.name = "Ground";
    existing.fallbackTileId = 1;
    CHECK(model.setTerrainDefinition(existing));
    TerrainDefinition temporary = existing;
    temporary.terrainId = 5;
    temporary.name = "Temporary";
    CHECK(model.setTerrainDefinition(temporary));
    CHECK(model.selectedTerrainId() == 5u);
    CHECK(model.undo());
    CHECK(model.selectedTerrainId() == 3u);
    CHECK(model.undo());
    CHECK(model.selectedTerrainId() == 0u);
}

TEST_CASE(AuthorDocumentRoundTripsThroughUnicodeDirectory)
{
    namespace fs = std::filesystem;
    const fs::path folder = fs::u8path(u8"ay2d_地图 含空格");
    const fs::path file = folder / fs::u8path(u8"港口.aytilemap.json");
    const auto encoded = file.generic_u8string();
    const std::string path(encoded.begin(), encoded.end());
    std::error_code ignored;
    fs::create_directories(folder, ignored);
    CHECK_FALSE(static_cast<bool>(ignored));

    TilemapDocument document;
    CHECK_TRUE(document.create(2u, 1u, 16u, 16u, 0u));
    CHECK_TRUE(document.paint(1u, 0u, 7u));
    CHECK_TRUE(document.save(path));
    TilemapDocument loaded;
    CHECK_TRUE(loaded.load(path));
    CHECK_TRUE(loaded.path() == path);
    CHECK_INT_EQ(loaded.tileAt(1, 0), 7u);

    fs::remove(file, ignored);
    fs::remove(folder, ignored);
}

TEST_CASE(AtlasTileSizeSuggestionPrefersCommonGridThenDocumentSize)
{
    CHECK_INT_EQ(suggestAtlasTileSize(272u, 128u, 32u), 16u);
    CHECK_INT_EQ(suggestAtlasTileSize(30u, 18u, 6u), 6u);
    CHECK_INT_EQ(suggestAtlasTileSize(7u, 5u, 16u), 5u);
}

TEST_CASE(AtlasImportPlanKeepsSourcePositionsWhenSkippingTransparentCells)
{
    TileAtlasImportRequest request;
    request.atlasId = 7u;
    request.name = "forest";
    request.sourcePath = "forest.png";
    request.imageWidth = 4u;
    request.imageHeight = 2u;
    request.tileWidth = 2u;
    request.tileHeight = 2u;
    request.firstTileId = 20u;
    request.folder = "Tiles/Forest";
    request.skipTransparent = true;
    std::vector<uint8_t> pixels(4u * 2u * 4u, 0u);
    for (uint32_t y = 0u; y < 2u; ++y) {
        for (uint32_t x = 2u; x < 4u; ++x) {
            const size_t index = (static_cast<size_t>(y) * 4u + x) * 4u;
            pixels[index + 0u] = 10u;
            pixels[index + 1u] = 20u;
            pixels[index + 2u] = 30u;
            pixels[index + 3u] = 255u;
        }
    }

    const TileAtlasImportPlan plan = planTileAtlasImport(request, pixels);
    CHECK_TRUE(static_cast<bool>(plan));
    CHECK_INT_EQ(plan.source.columns, 2u);
    CHECK_INT_EQ(plan.source.rows, 1u);
    CHECK_INT_EQ(static_cast<uint32_t>(plan.tiles.size()), 1u);
    CHECK_INT_EQ(plan.tiles[0].tileId, 20u);
    CHECK_INT_EQ(plan.tiles[0].sourceX, 2u);
    CHECK_INT_EQ(plan.tiles[0].sourceY, 0u);
    CHECK_INT_EQ(plan.tiles[0].previewRgba, 0x1e140affu);
}

TEST_CASE(AtlasImportPlanUsesExactMarginAndSpacingCoordinates)
{
    TileAtlasImportRequest request;
    request.atlasId = 1u;
    request.name = "spaced";
    request.sourcePath = "spaced.png";
    request.imageWidth = 8u;
    request.imageHeight = 4u;
    request.tileWidth = 2u;
    request.tileHeight = 2u;
    request.marginX = 1u;
    request.marginY = 1u;
    request.spacingX = 1u;
    request.firstTileId = 5u;
    request.skipTransparent = false;
    std::vector<uint8_t> pixels(8u * 4u * 4u, 0u);

    const TileAtlasImportPlan plan = planTileAtlasImport(request, pixels);
    CHECK_TRUE(static_cast<bool>(plan));
    CHECK_INT_EQ(plan.source.columns, 2u);
    CHECK_INT_EQ(plan.source.rows, 1u);
    CHECK_INT_EQ(plan.tiles[0].sourceX, 1u);
    CHECK_INT_EQ(plan.tiles[1].sourceX, 4u);
    CHECK_INT_EQ(plan.tiles[0].sourceY, 1u);
    CHECK_INT_EQ(plan.tiles[1].tileId, 6u);
}

TEST_CASE(AtlasImportPlanRejectsPixelMismatchAndIdOverflow)
{
    TileAtlasImportRequest request;
    request.atlasId = 1u;
    request.name = "bad";
    request.sourcePath = "bad.png";
    request.imageWidth = 2u;
    request.imageHeight = 1u;
    request.tileWidth = 1u;
    request.tileHeight = 1u;
    request.firstTileId = (std::numeric_limits<uint32_t>::max)();
    request.skipTransparent = false;

    CHECK_FALSE(static_cast<bool>(planTileAtlasImport(request, {})));
    std::vector<uint8_t> pixels(2u * 1u * 4u, 255u);
    const TileAtlasImportPlan overflow = planTileAtlasImport(request, pixels);
    CHECK_FALSE(static_cast<bool>(overflow));
    CHECK_FALSE(overflow.error.empty());
}

TEST_CASE(AtlasMetadataRecognizesTiledJsonAndTsx)
{
    const auto json = parseTileAtlasMetadata(R"json({
        "type":"tileset", "image":"sheet.png",
        "imagewidth":35, "imageheight":18,
        "tilewidth":16, "tileheight":16,
        "margin":1, "spacing":1, "columns":2, "tilecount":2,
        "tiles":[{"id":1,"class":"Cliff"}]
    })json", ".json", 35u, 18u);
    CHECK_TRUE(static_cast<bool>(json));
    CHECK_TRUE(json.metadata.format == TileAtlasMetadataFormat::TiledJson);
    CHECK_TRUE(json.metadata.layout == TileAtlasLayout::Grid);
    CHECK_INT_EQ(static_cast<uint32_t>(json.metadata.regions.size()), 2u);
    CHECK_INT_EQ(json.metadata.regions[1].sourceX, 18u);
    CHECK_TRUE(json.metadata.regions[1].name == "Cliff");

    const auto tsx = parseTileAtlasMetadata(R"xml(
        <tileset tilewidth="8" tileheight="8" tilecount="2" columns="2">
          <image source="tiles&amp;props.png" width="16" height="8"/>
        </tileset>)xml", ".tsx", 16u, 8u);
    CHECK_TRUE(static_cast<bool>(tsx));
    CHECK_TRUE(tsx.metadata.format == TileAtlasMetadataFormat::TiledTsx);
    CHECK_TRUE(tsx.metadata.imagePath == "tiles&props.png");
    CHECK_INT_EQ(tsx.metadata.regions[1].sourceX, 8u);
}

TEST_CASE(AtlasMetadataRecognizesOnlySafeTexturePackerFrames)
{
    const auto metadata = parseTileAtlasMetadata(R"json({
        "frames": {
          "tree": {"frame":{"x":1,"y":2,"w":7,"h":9},
                   "rotated":false,"trimmed":false},
          "rock": {"frame":{"x":12,"y":3,"w":4,"h":5},
                   "rotated":false,"trimmed":false}
        },
        "meta":{"image":"sheet.png","size":{"w":32,"h":16}}
    })json", ".json", 32u, 16u);
    CHECK_TRUE(static_cast<bool>(metadata));
    CHECK_TRUE(metadata.metadata.format
        == TileAtlasMetadataFormat::TexturePackerJson);
    CHECK_TRUE(metadata.metadata.layout == TileAtlasLayout::Regions);
    CHECK_INT_EQ(static_cast<uint32_t>(metadata.metadata.regions.size()), 2u);

    const auto rotated = parseTileAtlasMetadata(R"json({
        "frames":{"bad":{"frame":{"x":0,"y":0,"w":4,"h":4},
                               "rotated":true}},
        "meta":{"image":"sheet.png","size":{"w":8,"h":8}}
    })json", ".json", 8u, 8u);
    CHECK_TRUE(rotated.recognized);
    CHECK_FALSE(static_cast<bool>(rotated));
    CHECK_FALSE(rotated.error.empty());

    const auto unrelated = parseTileAtlasMetadata(
        R"json({"settings":{"image":"sheet.png"}})json",
        ".json", 8u, 8u);
    CHECK_FALSE(unrelated.recognized);
}

TEST_CASE(ExplicitAtlasRegionsUseExactPixelsAndRegionLayout)
{
    const char* path = "ay2d_editor_regions.aytilemap.json";
    TileAtlasImportRequest request;
    request.atlasId = 9u;
    request.name = "props";
    request.sourcePath = "props.png";
    request.imageWidth = 8u;
    request.imageHeight = 8u;
    request.firstTileId = 40u;
    request.skipTransparent = false;
    std::vector<uint8_t> pixels(8u * 8u * 4u, 255u);
    const TileAtlasImportPlan plan = planTileAtlasRegionImport(request, {
        {"Tree", 1u, 1u, 3u, 6u},
        {"Rock", 5u, 2u, 2u, 2u}}, pixels);
    CHECK_TRUE(static_cast<bool>(plan));
    CHECK_TRUE(plan.source.layout == TileAtlasLayout::Regions);
    CHECK_INT_EQ(plan.source.columns, 0u);
    CHECK_INT_EQ(plan.tiles[0].sourceWidth, 3u);
    CHECK_INT_EQ(plan.tiles[1].sourceX, 5u);
    CHECK_TRUE(plan.tiles[1].name == "Rock");

    TilemapDocument document;
    CHECK_TRUE(document.create(2u, 1u, 16u, 16u, 0u));
    CHECK_TRUE(document.importTileAtlas(
        plan.source, plan.folder, plan.tiles));
    CHECK_TRUE(document.tileAtlas(9u)->layout
        == TileAtlasLayout::Regions);
    CHECK_TRUE(document.save(path));
    TilemapDocument loaded;
    CHECK_TRUE(loaded.load(path));
    CHECK_NOT_NULL(loaded.tileAtlas(9u));
    CHECK_TRUE(loaded.tileAtlas(9u)->layout == TileAtlasLayout::Regions);
    CHECK_INT_EQ(loaded.tileAsset(41u)->sourceHeight, 2u);
    std::remove(path);
}

TEST_CASE(TileStampIsValidatedPersistedAndPaintedAsOneGesture)
{
    const char* path = "ay2d_editor_stamp.aytilemap.json";
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(4u, 2u, 16u, 16u, 0u));
    CHECK_TRUE(model.ensureTileAsset(2u, "Rock"));
    TileStampDefinition stamp;
    stamp.stampId = 3u;
    stamp.name = "Pair";
    stamp.cells = {{0, 0, 1u}, {1, 0, 2u}};
    CHECK_TRUE(model.setTileStamp(stamp));
    TileStampDefinition invalid = stamp;
    invalid.stampId = 4u;
    invalid.cells.push_back({0, 0, 99u});
    CHECK_FALSE(model.setTileStamp(invalid));
    CHECK_NULL(model.document().tileStamp(4u));
    CHECK_TRUE(model.setSelectedStampId(3u));
    model.setTool(PaintTool::Stamp);
    CHECK_TRUE(model.applyAt(2u, 1u));
    CHECK_INT_EQ(model.document().tileAt(2u, 1u), 1u);
    CHECK_INT_EQ(model.document().tileAt(3u, 1u), 2u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().tileAt(2u, 1u), 0u);
    CHECK_INT_EQ(model.document().tileAt(3u, 1u), 0u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().tileAt(3u, 1u), 2u);
    CHECK_TRUE(model.applyAt(3u, 0u));
    CHECK_INT_EQ(model.document().tileAt(3u, 0u), 1u);
    CHECK_TRUE(model.save(path));

    TilemapDocument loaded;
    CHECK_TRUE(loaded.load(path));
    CHECK_NOT_NULL(loaded.tileStamp(3u));
    CHECK_INT_EQ(static_cast<uint32_t>(loaded.tileStamp(3u)->cells.size()), 2u);
    CHECK_INT_EQ(loaded.tileStamp(3u)->cells[1].offsetCol, 1);
    std::remove(path);
}

TEST_CASE(SemanticStampKeepsTerrainAndResolvesAtDestination)
{
    const char* path = "ay2d_editor_semantic_stamp.aytilemap.json";
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(6u, 3u, 16u, 16u, 0u));
    CHECK_TRUE(model.ensureTileAsset(5u, "Marker"));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Path";
    terrain.fallbackTileId = 20u;
    terrain.rules = {{TerrainNeighbor_South, TerrainNeighbor_South, 21u}};
    CHECK_TRUE(model.setTerrainDefinition(terrain));
    CHECK_TRUE(model.document().paintTerrain(0u, 1u, 7u));
    CHECK_TRUE(model.document().paintTerrain(0u, 0u, 7u));
    CHECK_INT_EQ(model.document().tileAt(0u, 0u), 21u);
    CHECK_TRUE(model.document().paint(1u, 0u, 5u));
    CHECK_TRUE(model.setSelection(0u, 0u, 1u, 0u));
    CHECK_TRUE(model.saveSelectionAsStamp(9u, "Path marker"));
    const TileStampDefinition* stamp = model.document().tileStamp(9u);
    CHECK_NOT_NULL(stamp);
    CHECK_INT_EQ(stamp->cells.size(), 2u);
    CHECK_INT_EQ(stamp->cells[0].terrainId, 7u);
    CHECK_INT_EQ(stamp->cells[0].tileId, 21u);
    CHECK_INT_EQ(stamp->cells[1].terrainId, 0u);
    TileStampDefinition invalid = *stamp;
    invalid.stampId = 10u;
    invalid.cells[0].terrainId = 99u;
    CHECK_FALSE(model.setTileStamp(invalid));
    CHECK_TRUE(model.setSelectedStampId(9u));
    model.setTool(PaintTool::Stamp);
    CHECK_TRUE(model.applyAt(3u, 0u));
    CHECK_INT_EQ(model.document().terrainAt(3u, 0u), 7u);
    CHECK_INT_EQ(model.document().tileAt(3u, 0u), 20u);
    CHECK_INT_EQ(model.document().tileAt(4u, 0u), 5u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().terrainAt(3u, 0u), 0u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().tileAt(3u, 0u), 20u);
    CHECK_TRUE(model.save(path));

    TilemapDocument loaded;
    CHECK_TRUE(loaded.load(path));
    CHECK_INT_EQ(loaded.tileStamp(9u)->cells[0].terrainId, 7u);
    CHECK_TRUE(loaded.removeTerrainDefinition(7u));
    CHECK_INT_EQ(loaded.tileStamp(9u)->cells[0].terrainId, 0u);
    CHECK_INT_EQ(loaded.tileStamp(9u)->cells[0].tileId, 21u);
    std::remove(path);
}

TEST_CASE(CanvasTerrainDirectionsMatchTheNeighborOnTheYUpGrid)
{
    const TileCell cells[] = {{2, 3}, {3, 3}, {3, 2}, {3, 1},
                              {2, 1}, {1, 1}, {1, 2}, {1, 3}};
    for (size_t direction = 0; direction < 8; ++direction) {
        TilemapDocument document;
        CHECK(document.create(5, 5, 16, 16));
        TerrainDefinition terrain;
        terrain.terrainId = 4;
        terrain.name = "Terrain";
        CHECK(document.setTerrainDefinition(terrain));
        CHECK(document.paintTerrain(2, 2, terrain.terrainId));
        CHECK(document.paintTerrain(cells[direction].x, cells[direction].y, terrain.terrainId));
        CHECK_INT_EQ(kTerrainCanvasDirectionMasks[direction],
                     document.terrainNeighborMask(0, 2, 2));
    }
}

TEST_CASE(SelectedStampTransformsPreserveTerrainAndUndoAsOneEdit)
{
    const char* path = "ay2d_editor_transformed_stamp.aytilemap.json";
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(5u, 5u, 16u, 16u, 0u));
    CHECK_TRUE(model.ensureTileAsset(2u, "Terrain preview"));
    CHECK_TRUE(model.ensureTileAsset(3u, "Marker"));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Path";
    terrain.fallbackTileId = 2u;
    CHECK_TRUE(model.setTerrainDefinition(terrain));
    TileStampDefinition stamp;
    stamp.stampId = 4u;
    stamp.name = "Corner";
    stamp.cells = {{0, 0, 2u, 7u}, {1, 0, 3u, 0u}, {0, 1, 3u, 0u}};
    CHECK_TRUE(model.setTileStamp(stamp));

    CHECK_TRUE(model.rotateSelectedStampClockwise());
    const TileStampDefinition* rotated = model.document().tileStamp(4u);
    CHECK_INT_EQ(rotated->cells[0].offsetCol, 0);
    CHECK_INT_EQ(rotated->cells[0].offsetRow, 1);
    CHECK_INT_EQ(rotated->cells[0].terrainId, 7u);
    CHECK_INT_EQ(rotated->cells[2].offsetCol, 1);
    CHECK_INT_EQ(rotated->cells[2].offsetRow, 1);
    CHECK_TRUE(model.flipSelectedStampHorizontal());
    CHECK_INT_EQ(model.document().tileStamp(4u)->cells[0].offsetCol, 1);
    CHECK_TRUE(model.flipSelectedStampVertical());
    CHECK_INT_EQ(model.document().tileStamp(4u)->cells[0].offsetRow, 0);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().tileStamp(4u)->cells[0].offsetRow, 1);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().tileStamp(4u)->cells[0].offsetRow, 0);

    model.setTool(PaintTool::Stamp);
    CHECK_TRUE(model.applyAt(2u, 2u));
    CHECK_INT_EQ(model.document().terrainAt(3u, 2u), 7u);
    CHECK_INT_EQ(model.document().tileAt(2u, 2u), 3u);
    CHECK_INT_EQ(model.document().tileAt(3u, 3u), 3u);
    CHECK_TRUE(model.save(path));
    TilemapDocument loaded;
    CHECK_TRUE(loaded.load(path));
    CHECK_INT_EQ(loaded.tileStamp(4u)->cells[0].offsetRow, 0);
    CHECK_INT_EQ(loaded.tileStamp(4u)->cells[0].terrainId, 7u);
    std::remove(path);

    TileStampDefinition edge = stamp;
    edge.stampId = 5u;
    edge.cells = {{-4096, 4096, 2u}, {4096, 4096, 3u}};
    CHECK_TRUE(model.setTileStamp(edge));
    CHECK_FALSE(model.rotateSelectedStampClockwise());
    CHECK_INT_EQ(model.document().tileStamp(5u)->cells[0].offsetCol, -4096);
}

TEST_CASE(SavedStampCapturesPaintsAndRotatesShadowMasks)
{
    const char* path = "ay2d_editor_shadow_stamp.aytilemap.json";
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(3u, 3u, 16u, 16u, 0u));
    CHECK_TRUE(model.ensureTileAsset(2u, "Marker"));
    model.setSelectedTileId(2u);
    model.setTool(PaintTool::Pencil);
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_TRUE(model.document().paintShadow(0u, 0u, ShadowMask_TopLeft));
    CHECK_TRUE(model.document().paintShadow(1u, 0u, ShadowMask_BottomRight));
    CHECK_TRUE(model.setSelection(0u, 0u, 1u, 0u));
    CHECK_TRUE(model.saveSelectionAsStamp(5u, "Shaded pair"));
    const TileStampDefinition* stamp = model.document().tileStamp(5u);
    CHECK_NOT_NULL(stamp);
    CHECK_INT_EQ(stamp->cells.size(), 2u);
    CHECK_TRUE(stamp->cells[0].shadowMask == ShadowMask_TopLeft);
    CHECK_TRUE(stamp->cells[1].shadowMask == ShadowMask_BottomRight);
    CHECK_INT_EQ(stamp->cells[1].tileId, 0u);

    CHECK_TRUE(model.document().paintShadow(1u, 2u, ShadowMask_TopRight));
    model.setTool(PaintTool::Stamp);
    CHECK_TRUE(model.applyAt(0u, 2u));
    CHECK_INT_EQ(model.document().tileAt(0u, 2u), 2u);
    CHECK_INT_EQ(model.document().shadowMaskAt(0u, 2u), ShadowMask_TopLeft);
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 2u), ShadowMask_BottomRight);

    TileStampDefinition legacy;
    legacy.stampId = 6u;
    legacy.name = "Legacy";
    legacy.cells = {{0, 0, 2u}};
    CHECK_TRUE(model.setTileStamp(legacy));
    CHECK_TRUE(model.document().paintShadow(2u, 2u, ShadowMask_TopLeft));
    CHECK_TRUE(model.document().paintStamp(2u, 2u, 6u) > 0u);
    CHECK_INT_EQ(model.document().shadowMaskAt(2u, 2u), ShadowMask_TopLeft);
    TileStampDefinition clear = legacy;
    clear.stampId = 7u;
    clear.name = "Clear shadow";
    clear.cells[0].shadowMask = ShadowMask_None;
    CHECK_TRUE(model.setTileStamp(clear));
    CHECK_TRUE(model.document().paintStamp(2u, 2u, 7u) > 0u);
    CHECK_INT_EQ(model.document().shadowMaskAt(2u, 2u), ShadowMask_None);
    CHECK_TRUE(model.setSelectedStampId(5u));
    CHECK_TRUE(model.rotateSelectedStampClockwise());
    stamp = model.document().tileStamp(5u);
    CHECK_INT_EQ(stamp->cells[0].offsetRow, 1);
    CHECK_INT_EQ(stamp->cells[1].offsetRow, 0);
    CHECK_TRUE(stamp->cells[0].shadowMask == ShadowMask_TopRight);
    CHECK_TRUE(stamp->cells[1].shadowMask == ShadowMask_BottomLeft);
    CHECK_TRUE(model.save(path));
    TilemapDocument loaded;
    CHECK_TRUE(loaded.load(path));
    CHECK_TRUE(loaded.tileStamp(5u)->cells[0].shadowMask
        == ShadowMask_TopRight);
    CHECK_FALSE(loaded.tileStamp(6u)->cells[0].shadowMask.has_value());
    std::remove(path);
}

TEST_CASE(DuplicateAndRenameSavedStampPreservesSemanticCells)
{
    const char* path = "ay2d_editor_copied_stamp.aytilemap.json";
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(3u, 3u, 16u, 16u, 0u));
    CHECK_TRUE(model.ensureTileAsset(2u, "Terrain art"));
    CHECK_TRUE(model.ensureTileAsset(3u, "Marker"));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Path";
    terrain.fallbackTileId = 2u;
    CHECK_TRUE(model.setTerrainDefinition(terrain));
    TileStampDefinition stamp;
    stamp.stampId = 4u;
    stamp.name = "Corner";
    stamp.cells = {{0, 0, 2u, 7u}, {1, 0, 3u, 0u}};
    CHECK_TRUE(model.setTileStamp(stamp));

    CHECK_TRUE(model.duplicateSelectedStamp());
    const uint32_t copiedId = model.selectedStampId();
    CHECK_TRUE(copiedId != 0u && copiedId != 4u);
    CHECK_TRUE(model.document().tileStamp(copiedId)->name == "Corner Copy");
    CHECK_INT_EQ(model.document().tileStamp(copiedId)->cells[0].terrainId, 7u);
    CHECK_TRUE(model.document().tileStamp(4u)->name == "Corner");
    CHECK_FALSE(model.renameSelectedStamp(""));
    CHECK_FALSE(model.renameSelectedStamp("Corner Copy"));
    CHECK_TRUE(model.renameSelectedStamp("Entrance"));
    CHECK_TRUE(model.document().tileStamp(copiedId)->name == "Entrance");
    CHECK_TRUE(model.undo());
    CHECK_TRUE(model.document().tileStamp(copiedId)->name == "Corner Copy");
    CHECK_TRUE(model.redo());
    CHECK_TRUE(model.document().tileStamp(copiedId)->name == "Entrance");
    CHECK_TRUE(model.save(path));
    TilemapDocument loaded;
    CHECK_TRUE(loaded.load(path));
    CHECK_TRUE(loaded.tileStamp(copiedId)->name == "Entrance");
    CHECK_INT_EQ(loaded.tileStamp(copiedId)->cells[0].terrainId, 7u);
    std::remove(path);

    CHECK_TRUE(model.undo());
    CHECK_TRUE(model.undo());
    CHECK_TRUE(model.document().tileStamp(copiedId) == nullptr);
    CHECK_TRUE(model.document().tileStamp(4u)->name == "Corner");
}

TEST_CASE(ReplaceManualTilesStaysOnActiveLayerAndKeepsTerrain)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(3u, 2u, 16u, 16u, 0u));
    CHECK_TRUE(model.ensureTileAsset(2u, "Old"));
    CHECK_TRUE(model.ensureTileAsset(3u, "New"));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Old art terrain";
    terrain.fallbackTileId = 2u;
    CHECK_TRUE(model.setTerrainDefinition(terrain));
    model.setSelectedTerrainId(7u);
    model.setTool(PaintTool::Terrain);
    CHECK_TRUE(model.applyAt(1u, 0u));
    model.setTool(PaintTool::Pencil);
    model.setSelectedTileId(2u);
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_TRUE(model.applyAt(2u, 0u));
    CHECK_TRUE(model.addLayer("Objects"));
    CHECK_TRUE(model.setActiveLayer(1u));
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_TRUE(model.replaceManualTiles(2u, 3u));
    CHECK_INT_EQ(model.document().tileAtLayer(1u, 0u, 0u), 3u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 0u), 2u);
    CHECK_TRUE(model.setActiveLayer(0u));
    CHECK_TRUE(model.replaceManualTiles(2u, 3u));
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 0u), 3u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 2u, 0u), 3u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 1u, 0u), 2u);
    CHECK_INT_EQ(model.document().terrainAtLayer(0u, 1u, 0u), 7u);
    CHECK_FALSE(model.replaceManualTiles(2u, 3u));
    CHECK_FALSE(model.replaceManualTiles(3u, 3u));
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 0u), 2u);
    CHECK_INT_EQ(model.document().tileAtLayer(1u, 0u, 0u), 3u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 2u, 0u), 3u);
}

TEST_CASE(ReplaceManualTilesCanTargetOnlySelectedRegion)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(4u, 2u, 16u, 16u, 0u));
    CHECK_FALSE(model.replaceManualTilesInSelection(2u, 3u));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Ground";
    terrain.fallbackTileId = 2u;
    CHECK_TRUE(model.setTerrainDefinition(terrain));
    model.setSelectedTerrainId(7u);
    model.setTool(PaintTool::Terrain);
    CHECK_TRUE(model.applyAt(1u, 0u));
    model.setSelectedTileId(2u);
    model.setTool(PaintTool::Pencil);
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_TRUE(model.applyAt(2u, 0u));
    CHECK_TRUE(model.addLayer("Other"));
    CHECK_TRUE(model.setActiveLayer(1u));
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_TRUE(model.setActiveLayer(0u));
    CHECK_TRUE(model.setSelection(0u, 0u, 1u, 0u));
    CHECK_TRUE(model.replaceManualTilesInSelection(2u, 3u));
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 0u), 3u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 1u, 0u), 2u);
    CHECK_INT_EQ(model.document().terrainAtLayer(0u, 1u, 0u), 7u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 2u, 0u), 2u);
    CHECK_INT_EQ(model.document().tileAtLayer(1u, 0u, 0u), 2u);
    CHECK_FALSE(model.replaceManualTilesInSelection(2u, 3u));
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 0u), 2u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 0u), 3u);
    CHECK_INT_EQ(model.document().replaceManualTilesInRect(
        8u, 0u, 9u, 0u, 2u, 3u), 0u);
}

TEST_CASE(ShiftMapMovesLayersTerrainAndShadowsWithOneUndo)
{
    const char* path = "ay2d_editor_shifted_map.aytilemap.json";
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(4u, 3u, 16u, 16u, 0u));
    CHECK_TRUE(model.ensureTileAsset(2u, "Ground"));
    CHECK_TRUE(model.ensureTileAsset(3u, "Object"));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Path";
    terrain.fallbackTileId = 2u;
    CHECK_TRUE(model.setTerrainDefinition(terrain));
    model.setSelectedTileId(2u);
    model.setTool(PaintTool::Pencil);
    CHECK_TRUE(model.applyAt(0u, 0u));
    model.setSelectedTerrainId(7u);
    model.setTool(PaintTool::Terrain);
    CHECK_TRUE(model.applyAt(1u, 1u));
    CHECK_TRUE(model.setSelectedShadowMask(ShadowMask_All));
    model.setTool(PaintTool::Shadow);
    CHECK_TRUE(model.applyAt(2u, 0u));
    CHECK_TRUE(model.addLayer("Objects"));
    CHECK_TRUE(model.setActiveLayer(1u));
    model.setSelectedTileId(3u);
    model.setTool(PaintTool::Pencil);
    CHECK_TRUE(model.applyAt(1u, 0u));
    CHECK_TRUE(model.applyAt(3u, 1u));
    CHECK_TRUE(model.setSelection(0u, 0u, 1u, 1u));

    CHECK_FALSE(model.shiftMap(0, 0));
    CHECK_FALSE(model.shiftMap(4, 0));
    CHECK_FALSE(model.shiftMap(0, -3));
    CHECK_TRUE(model.shiftMap(1, 1));
    CHECK_FALSE(model.selection().valid);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 1u, 1u), 2u);
    CHECK_INT_EQ(model.document().terrainAtLayer(0u, 2u, 2u), 7u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 2u, 2u), 2u);
    CHECK_INT_EQ(model.document().tileAtLayer(1u, 2u, 1u), 3u);
    CHECK_INT_EQ(model.document().tileAtLayer(1u, 3u, 2u), 0u);
    CHECK_INT_EQ(model.document().shadowMaskAt(3u, 1u), ShadowMask_All);
    CHECK_INT_EQ(model.document().shadowMaskAt(2u, 0u), ShadowMask_None);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 0u), 2u);
    CHECK_INT_EQ(model.document().terrainAtLayer(0u, 1u, 1u), 7u);
    CHECK_INT_EQ(model.document().tileAtLayer(1u, 3u, 1u), 3u);
    CHECK_INT_EQ(model.document().shadowMaskAt(2u, 0u), ShadowMask_All);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().terrainAtLayer(0u, 2u, 2u), 7u);
    CHECK_TRUE(model.save(path));
    TilemapDocument loaded;
    CHECK_TRUE(loaded.load(path));
    CHECK_INT_EQ(loaded.tileAtLayer(1u, 2u, 1u), 3u);
    CHECK_INT_EQ(loaded.terrainAtLayer(0u, 2u, 2u), 7u);
    CHECK_INT_EQ(loaded.shadowMaskAt(3u, 1u), ShadowMask_All);
    std::remove(path);
    CHECK_TRUE(model.shiftMap(-1, -1));
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 0u), 2u);
    CHECK_INT_EQ(model.document().terrainAtLayer(0u, 1u, 1u), 7u);
    CHECK_INT_EQ(model.document().shadowMaskAt(2u, 0u), ShadowMask_All);
    CHECK_INT_EQ(model.document().tileAtLayer(1u, 3u, 1u), 0u);
}

TEST_CASE(TileShadowMasksAreIndependentPersistedAndUndoable)
{
    const char* path = "ay2d_editor_shadows.aytilemap.json";
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(3u, 2u, 16u, 16u, 0u));
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 1u), ShadowMask_None);
    CHECK_INT_EQ(model.document().shadowColor(), 0x00000080u);
    CHECK_FALSE(model.setSelectedShadowMask(0x10u));
    CHECK_TRUE(model.setSelectedShadowMask(
        ShadowMask_TopLeft | ShadowMask_BottomLeft));
    model.setTool(PaintTool::Shadow);
    model.beginGesture();
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_TRUE(model.applyAt(1u, 0u));
    CHECK_TRUE(model.endGesture());
    CHECK_INT_EQ(model.document().shadowMaskAt(0u, 0u), 0x05u);
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 0u), 0x05u);
    CHECK_INT_EQ(model.document().tileAt(0u, 0u), 0u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().shadowMaskAt(0u, 0u), 0u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 0u), 0x05u);

    CHECK_TRUE(model.setSelectedShadowMask(ShadowMask_None));
    CHECK_TRUE(model.applyAt(1u, 0u));
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 0u), 0u);
    CHECK_TRUE(model.setShadowColor(0x102030a0u));
    CHECK_TRUE(model.save(path));

    TilemapDocument loaded;
    CHECK_TRUE(loaded.load(path));
    CHECK_INT_EQ(loaded.shadowColor(), 0x102030a0u);
    CHECK_INT_EQ(loaded.shadowMaskAt(0u, 0u), 0x05u);
    CHECK_INT_EQ(loaded.shadowMaskAt(1u, 0u), 0u);
    CHECK_FALSE(loaded.paintShadow(0u, 0u, 0xf0u));
    std::remove(path);
}

TEST_CASE(TileShadowMasksPreserveTheirResizeOverlap)
{
    TilemapDocument document;
    CHECK_TRUE(document.create(2u, 2u, 16u, 16u, 0u));
    CHECK_TRUE(document.paintShadow(1u, 1u, ShadowMask_BottomRight));
    CHECK_TRUE(document.resize(3u, 3u, 8u, 8u, 0u));
    CHECK_INT_EQ(document.shadowMaskAt(1u, 1u), ShadowMask_BottomRight);
    CHECK_INT_EQ(document.shadowMaskAt(2u, 2u), ShadowMask_None);
    CHECK_TRUE(document.resize(1u, 1u, 8u, 8u, 0u));
    CHECK_INT_EQ(document.shadowMasks().size(), 1u);
    CHECK_INT_EQ(document.shadowMaskAt(0u, 0u), ShadowMask_None);
}

TEST_CASE(ShadowFillRespectsMaskBoundariesAndUndo)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(4u, 3u, 16u, 16u, 0u));
    model.beginGesture();
    CHECK_TRUE(model.document().paintShadow(1u, 0u, ShadowMask_All));
    CHECK_TRUE(model.document().paintShadow(1u, 1u, ShadowMask_All));
    CHECK_TRUE(model.document().paintShadow(1u, 2u, ShadowMask_All));
    CHECK_TRUE(model.document().paintShadow(3u, 2u, ShadowMask_TopLeft));
    CHECK_TRUE(model.document().paint(0u, 0u, 7u));
    CHECK_TRUE(model.endGesture());
    CHECK_INT_EQ(model.document().floodFillShadow(
        4u, 0u, ShadowMask_TopRight), 0u);
    CHECK_INT_EQ(model.document().floodFillShadow(
        0u, 0u, 0xf0u), 0u);
    CHECK_INT_EQ(model.document().shadowMaskAt(0u, 0u), ShadowMask_None);

    CHECK_TRUE(model.setSelectedShadowMask(ShadowMask_TopRight));
    model.setTool(PaintTool::ShadowFill);
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_INT_EQ(model.document().shadowMaskAt(0u, 2u),
                 ShadowMask_TopRight);
    CHECK_INT_EQ(model.document().shadowMaskAt(2u, 0u), ShadowMask_None);
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 1u), ShadowMask_All);
    CHECK_INT_EQ(model.document().tileAt(0u, 0u), 7u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().shadowMaskAt(0u, 2u), ShadowMask_None);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().shadowMaskAt(0u, 2u),
                 ShadowMask_TopRight);

    CHECK_TRUE(model.setSelectedShadowMask(ShadowMask_None));
    CHECK_TRUE(model.applyAt(0u, 1u));
    CHECK_INT_EQ(model.document().shadowMaskAt(0u, 0u), ShadowMask_None);
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 0u), ShadowMask_All);
    CHECK_FALSE(model.applyAt(0u, 1u));
}

TEST_CASE(ShadowRectangleClipsAndPreservesTiles)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(3u, 3u, 16u, 16u, 0u));
    model.beginGesture();
    CHECK_TRUE(model.document().paint(1u, 1u, 9u));
    CHECK_TRUE(model.endGesture());
    CHECK_TRUE(model.setSelectedShadowMask(ShadowMask_BottomRight));
    model.setTool(PaintTool::ShadowRectangle);
    CHECK_TRUE(model.applyShadowRectangle(4u, 4u, 1u, 1u));
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 1u),
                 ShadowMask_BottomRight);
    CHECK_INT_EQ(model.document().shadowMaskAt(2u, 2u),
                 ShadowMask_BottomRight);
    CHECK_INT_EQ(model.document().shadowMaskAt(0u, 0u), ShadowMask_None);
    CHECK_INT_EQ(model.document().tileAt(1u, 1u), 9u);
    CHECK_INT_EQ(model.document().paintShadowRect(
        0u, 0u, 2u, 2u, 0xf0u), 0u);
    CHECK_FALSE(model.applyShadowRectangle(1u, 1u, 2u, 2u));
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 1u), ShadowMask_None);
    CHECK_INT_EQ(model.document().tileAt(1u, 1u), 9u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().shadowMaskAt(2u, 2u),
                 ShadowMask_BottomRight);
    CHECK_TRUE(model.setSelectedShadowMask(ShadowMask_None));
    CHECK_TRUE(model.applyShadowRectangle(1u, 1u, 2u, 2u));
    CHECK_INT_EQ(model.document().shadowMaskAt(2u, 2u), ShadowMask_None);
}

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

TEST_CASE(DeepViewportZoomKeepsTheCursorWorldPosition)
{
    Viewport2DModel viewport;
    viewport.setViewport(800, 600);
    const ayt::math::FVector2 center{4096.001f, 4096.001f};
    const ayt::math::FVector2 anchor{101.25f, 155.5f};
    for (const float factor : {1.0f, 1.1f, 0.9f}) {
        viewport.setCamera(center, 0.1f);
        const auto world = viewport.screenToWorld(anchor);
        const auto before = viewport.worldToScreen(world);
        viewport.zoomAt(factor, anchor);
        const auto after = viewport.worldToScreen(world);
        const float tolerance = factor == 1.0f ? 1e-6f : 0.2f;
        CHECK_FLOAT_EQ(after.x, before.x, tolerance);
        CHECK_FLOAT_EQ(after.y, before.y, tolerance);
    }
}

TEST_CASE(ViewportInvalidWorldPointDoesNotAliasDocumentCell)
{
    Viewport2DModel viewport;
    viewport.setGrid(16.0f, 16.0f, {100.0f, 200.0f});
    const int32_t invalid = (std::numeric_limits<int32_t>::min)();
    const float nan = (std::numeric_limits<float>::quiet_NaN)();
    const TileCell badNan = viewport.worldToCell({nan, 201.0f});
    CHECK_INT_EQ(badNan.x, invalid);
    CHECK_INT_EQ(badNan.y, invalid);
    const TileCell tooFar = viewport.worldToCell({1.0e20f, 201.0f});
    CHECK_INT_EQ(tooFar.x, invalid);
    CHECK_INT_EQ(tooFar.y, invalid);
    const TileCell origin = viewport.worldToCell({101.0f, 201.0f});
    CHECK_INT_EQ(origin.x, 0);
    CHECK_INT_EQ(origin.y, 0);
}

TEST_CASE(ViewportRejectsNonFiniteStateUpdates)
{
    Viewport2DModel viewport;
    viewport.setViewport(800u, 400u);
    viewport.setCamera({10.0f, 20.0f}, 200.0f);
    viewport.setGrid(16.0f, 16.0f, {100.0f, 200.0f});
    const float nan = (std::numeric_limits<float>::quiet_NaN)();
    const float inf = (std::numeric_limits<float>::infinity)();

    viewport.setCamera({nan, 20.0f}, 100.0f);
    viewport.setCamera({5.0f, 6.0f}, nan);
    viewport.panPixels(inf, 4.0f);
    viewport.zoomAt(nan, {400.0f, 200.0f});
    viewport.zoomAt(2.0f, {nan, 200.0f});
    viewport.zoomAt(0.0001f,
                    {(std::numeric_limits<float>::max)(),
                     (std::numeric_limits<float>::max)()});
    viewport.setGrid(nan, 16.0f, {100.0f, 200.0f});
    viewport.setGrid(16.0f, 16.0f, {nan, 200.0f});

    const auto center = viewport.center();
    CHECK_FLOAT_EQ(center.x, 10.0f, 1e-5f);
    CHECK_FLOAT_EQ(center.y, 20.0f, 1e-5f);
    CHECK_FLOAT_EQ(viewport.verticalWorldSize(), 200.0f, 1e-5f);
    const TileCell cell = viewport.worldToCell({101.0f, 201.0f});
    CHECK_INT_EQ(cell.x, 0);
    CHECK_INT_EQ(cell.y, 0);

    viewport.setCamera({10.0f, 20.0f}, 10'000'000.0f);
    viewport.panPixels((std::numeric_limits<float>::max)(), 0.0f);
    CHECK_FLOAT_EQ(viewport.center().x, 10.0f, 1e-5f);
    CHECK_FLOAT_EQ(viewport.center().y, 20.0f, 1e-5f);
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

TEST_CASE(ModelAnimationPreviewResolvesTimelineWithoutMutatingDocument)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.setAnimation(4u, {{5u, 100u}, {6u, 250u}}));
    CHECK_INT_EQ(model.animationPreviewTileId(4u, 0u), 5u);
    CHECK_INT_EQ(model.animationPreviewTileId(4u, 99u), 5u);
    CHECK_INT_EQ(model.animationPreviewTileId(4u, 100u), 6u);
    CHECK_INT_EQ(model.animationPreviewTileId(4u, 349u), 6u);
    CHECK_INT_EQ(model.animationPreviewTileId(4u, 350u), 5u);
    CHECK_INT_EQ(model.animationPreviewTileId(99u, 120u), 99u);
    CHECK_INT_EQ(model.document().animations().at(4u).size(), 2u);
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

TEST_CASE(DocumentLinePaintsBothEndpointsAcrossSlopesAndRejectsInvalidEndpoints)
{
    TilemapDocument document;
    CHECK_TRUE(document.create(7u, 7u, 16u, 16u, 0u));
    CHECK_INT_EQ(document.paintLine(1u, 1u, 5u, 3u, 7u), 5u);
    CHECK_INT_EQ(document.tileAt(1u, 1u), 7u);
    CHECK_INT_EQ(document.tileAt(2u, 1u), 7u);
    CHECK_INT_EQ(document.tileAt(3u, 2u), 7u);
    CHECK_INT_EQ(document.tileAt(4u, 2u), 7u);
    CHECK_INT_EQ(document.tileAt(5u, 3u), 7u);
    CHECK_INT_EQ(document.tileAt(3u, 1u), 0u);
    CHECK_INT_EQ(document.paintLine(5u, 6u, 3u, 2u, 9u), 5u);
    CHECK_INT_EQ(document.tileAt(5u, 6u), 9u);
    CHECK_INT_EQ(document.tileAt(5u, 5u), 9u);
    CHECK_INT_EQ(document.tileAt(4u, 4u), 9u);
    CHECK_INT_EQ(document.tileAt(4u, 3u), 9u);
    CHECK_INT_EQ(document.tileAt(3u, 2u), 9u);
    const auto before = document.snapshot();
    CHECK_INT_EQ(document.paintLine(0u, 0u, 7u, 0u, 4u), 0u);
    CHECK_TRUE(document.snapshot() == before);
}

TEST_CASE(ModelLineIsOneUndoableGesture)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(6u, 5u, 16u, 16u, 0u));
    model.setSelectedTileId(11u);
    model.setTool(PaintTool::Line);
    model.beginGesture();
    CHECK_TRUE(model.applyLine(0u, 4u, 4u, 0u));
    CHECK_TRUE(model.endGesture());
    CHECK_INT_EQ(model.document().tileAt(0u, 4u), 11u);
    CHECK_INT_EQ(model.document().tileAt(2u, 2u), 11u);
    CHECK_INT_EQ(model.document().tileAt(4u, 0u), 11u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().tileAt(0u, 4u), 0u);
    CHECK_INT_EQ(model.document().tileAt(4u, 0u), 0u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().tileAt(2u, 2u), 11u);
}

TEST_CASE(DocumentLineClearsTerrainProvenanceAndRefreshesNeighbor)
{
    TilemapDocument document;
    CHECK_TRUE(document.create(3u, 2u, 16u, 16u, 0u));
    TerrainDefinition terrain;
    terrain.terrainId = 1u;
    terrain.name = "Connected";
    terrain.fallbackTileId = 10u;
    terrain.rules = {{TerrainNeighbor_East, TerrainNeighbor_East, 11u}};
    CHECK_TRUE(document.setTerrainDefinition(terrain));
    CHECK_TRUE(document.paintTerrain(0u, 0u, 1u));
    CHECK_TRUE(document.paintTerrain(1u, 0u, 1u));
    CHECK_INT_EQ(document.tileAt(0u, 0u), 11u);
    CHECK_INT_EQ(document.paintLine(1u, 0u, 1u, 1u, 7u), 3u);
    CHECK_INT_EQ(document.terrainAt(1u, 0u), 0u);
    CHECK_INT_EQ(document.tileAt(0u, 0u), 10u);
    CHECK_INT_EQ(document.tileAt(1u, 1u), 7u);
}

TEST_CASE(DocumentTerrainLineWritesProvenanceAndResolvesNeighborsOnce)
{
    TilemapDocument document;
    CHECK_TRUE(document.create(5u, 3u, 16u, 16u, 0u));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Road";
    terrain.fallbackTileId = 20u;
    terrain.rules = {{TerrainNeighbor_East, TerrainNeighbor_East, 21u}};
    CHECK_TRUE(document.setTerrainDefinition(terrain));
    CHECK_TRUE(document.paintTerrainLine(0u, 0u, 3u, 0u, 7u) >= 4u);
    for (uint32_t col = 0u; col < 4u; ++col) {
        CHECK_INT_EQ(document.terrainAt(col, 0u), 7u);
        CHECK_INT_EQ(document.tileAt(col, 0u), col < 3u ? 21u : 20u);
    }
    CHECK_INT_EQ(document.terrainAt(4u, 0u), 0u);
    CHECK_TRUE(document.paintTerrainLine(3u, 0u, 3u, 2u, 7u) >= 2u);
    CHECK_INT_EQ(document.terrainAt(3u, 2u), 7u);
    CHECK_INT_EQ(document.paintTerrainLine(0u, 0u, 3u, 0u, 7u), 0u);
    const auto before = document.snapshot();
    CHECK_INT_EQ(document.paintTerrainLine(0u, 0u, 5u, 0u, 7u), 0u);
    CHECK_INT_EQ(document.paintTerrainLine(0u, 0u, 3u, 0u, 99u), 0u);
    CHECK_TRUE(document.snapshot() == before);
}

TEST_CASE(ModelTerrainLineIsOneUndoableGesture)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(5u, 3u, 16u, 16u, 0u));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Road";
    terrain.fallbackTileId = 20u;
    CHECK_TRUE(model.setTerrainDefinition(terrain));
    model.setSelectedTerrainId(7u);
    model.setTool(PaintTool::TerrainLine);
    model.beginGesture();
    CHECK_TRUE(model.applyTerrainLine(0u, 0u, 4u, 2u));
    CHECK_TRUE(model.endGesture());
    CHECK_INT_EQ(model.document().terrainAt(0u, 0u), 7u);
    CHECK_INT_EQ(model.document().terrainAt(2u, 1u), 7u);
    CHECK_INT_EQ(model.document().terrainAt(4u, 2u), 7u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().terrainAt(0u, 0u), 0u);
    CHECK_INT_EQ(model.document().terrainAt(4u, 2u), 0u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().terrainAt(2u, 1u), 7u);
    CHECK_FALSE(model.applyTerrainLine(0u, 0u, 4u, 2u));
}

TEST_CASE(DocumentTerrainRectangleClipsAndResolvesVariants)
{
    TilemapDocument document;
    CHECK_TRUE(document.create(4u, 3u, 16u, 16u, 0u));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Road";
    terrain.fallbackTileId = 20u;
    terrain.rules = {{TerrainNeighbor_East, TerrainNeighbor_East, 21u}};
    CHECK_TRUE(document.setTerrainDefinition(terrain));
    CHECK_TRUE(document.paintTerrainRect(2u, 2u, 1u, 1u, 7u) >= 4u);
    CHECK_INT_EQ(document.terrainAt(1u, 1u), 7u);
    CHECK_INT_EQ(document.terrainAt(2u, 2u), 7u);
    CHECK_INT_EQ(document.tileAt(1u, 1u), 21u);
    CHECK_INT_EQ(document.tileAt(2u, 1u), 20u);
    CHECK_INT_EQ(document.terrainAt(3u, 1u), 0u);
    CHECK_TRUE(document.paintTerrainRect(2u, 1u, 99u, 2u, 7u) >= 2u);
    CHECK_INT_EQ(document.terrainAt(3u, 2u), 7u);
    CHECK_INT_EQ(document.tileAt(2u, 1u), 21u);
    CHECK_INT_EQ(document.paintTerrainRect(1u, 1u, 3u, 2u, 7u), 0u);
    const auto before = document.snapshot();
    CHECK_INT_EQ(document.paintTerrainRect(10u, 10u, 99u, 99u, 7u), 0u);
    CHECK_INT_EQ(document.paintTerrainRect(0u, 0u, 3u, 2u, 99u), 0u);
    CHECK_TRUE(document.snapshot() == before);
}

TEST_CASE(ModelTerrainRectangleIsOneUndoableGesture)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(4u, 3u, 16u, 16u, 0u));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Road";
    terrain.fallbackTileId = 20u;
    CHECK_TRUE(model.setTerrainDefinition(terrain));
    model.setSelectedTerrainId(7u);
    model.setTool(PaintTool::TerrainRectangle);
    model.beginGesture();
    CHECK_TRUE(model.applyTerrainRectangle(1u, 1u, 3u, 2u));
    CHECK_TRUE(model.endGesture());
    CHECK_INT_EQ(model.document().terrainAt(1u, 1u), 7u);
    CHECK_INT_EQ(model.document().terrainAt(3u, 2u), 7u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().terrainAt(1u, 1u), 0u);
    CHECK_INT_EQ(model.document().terrainAt(3u, 2u), 0u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().terrainAt(3u, 2u), 7u);
    CHECK_FALSE(model.applyTerrainRectangle(1u, 1u, 3u, 2u));
}

TEST_CASE(RectangleOutlineVisitsPerimeterOnceAndKeepsInterior)
{
    uint32_t visits = 0u;
    forEachTileRectOutlineCell(3u, 2u, 1u, 0u,
        [&](uint32_t, uint32_t) { ++visits; });
    CHECK_INT_EQ(visits, 8u);
    visits = 0u;
    forEachTileRectOutlineCell(1u, 1u, 1u, 1u,
        [&](uint32_t, uint32_t) { ++visits; });
    CHECK_INT_EQ(visits, 1u);

    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(5u, 4u, 16u, 16u, 0u));
    model.setSelectedTileId(9u);
    CHECK_TRUE(model.applyRectangleOutline(0u, 0u, 4u, 3u));
    CHECK_INT_EQ(model.document().tileAt(2u, 0u), 9u);
    CHECK_INT_EQ(model.document().tileAt(4u, 2u), 9u);
    CHECK_INT_EQ(model.document().tileAt(2u, 2u), 0u);
    CHECK_FALSE(model.applyRectangleOutline(0u, 0u, 4u, 3u));
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().tileAt(2u, 0u), 0u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().tileAt(4u, 2u), 9u);
    CHECK_INT_EQ(model.document().paintRectOutline(3u, 1u, 99u, 2u, 4u), 4u);
    CHECK_INT_EQ(model.document().tileAt(3u, 1u), 4u);
    CHECK_INT_EQ(model.document().tileAt(4u, 2u), 4u);
    CHECK_INT_EQ(model.document().paintRectOutline(99u, 1u, 100u, 2u, 4u), 0u);
}

TEST_CASE(TerrainOutlineRecomputesEdgesAndIsOneUndoStep)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(5u, 5u, 16u, 16u, 0u));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Road";
    terrain.fallbackTileId = 20u;
    terrain.rules = {{TerrainNeighbor_East, TerrainNeighbor_East, 21u}};
    CHECK_TRUE(model.setTerrainDefinition(terrain));
    model.setSelectedTerrainId(7u);
    model.setTool(PaintTool::TerrainRectangleOutline);
    model.beginGesture();
    CHECK_TRUE(model.applyTerrainRectangleOutline(1u, 1u, 3u, 3u));
    CHECK_TRUE(model.endGesture());
    CHECK_INT_EQ(model.document().terrainAt(1u, 1u), 7u);
    CHECK_INT_EQ(model.document().terrainAt(2u, 1u), 7u);
    CHECK_INT_EQ(model.document().tileAt(1u, 1u), 21u);
    CHECK_INT_EQ(model.document().terrainAt(2u, 2u), 0u);
    CHECK_FALSE(model.applyTerrainRectangleOutline(1u, 1u, 3u, 3u));
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().terrainAt(1u, 1u), 0u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().terrainAt(3u, 3u), 7u);
    CHECK_TRUE(model.applyTerrainRectangleOutline(0u, 0u, 4u, 4u));
    CHECK_INT_EQ(model.document().terrainAt(2u, 2u), 0u);
    model.setSelectedTerrainId(99u);
    CHECK_FALSE(model.applyTerrainRectangleOutline(0u, 0u, 4u, 4u));
}

TEST_CASE(ModelSelectionCopiesCutsPastesMovesAndDeletesAsSingleCommands)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(6u, 4u, 16u, 16u, 0u));
    model.setSelectedTileId(7u);
    CHECK_TRUE(model.applyRectangle(1u, 1u, 2u, 2u));
    CHECK_TRUE(model.document().paintShadow(
        2u, 2u, ShadowMask_BottomRight));
    CHECK_TRUE(model.setSelection(1u, 1u, 2u, 2u));
    CHECK_INT_EQ(model.selection().width(), 2u);
    CHECK_TRUE(model.copySelection());
    CHECK_TRUE(model.hasClipboard());
    CHECK_TRUE(model.pasteSelection(4u, 0u));
    CHECK_INT_EQ(model.document().tileAt(4u, 0u), 7u);
    CHECK_INT_EQ(model.document().shadowMaskAt(5u, 1u),
                 ShadowMask_BottomRight);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().tileAt(4u, 0u), 0u);
    CHECK_TRUE(model.redo());

    CHECK_TRUE(model.moveSelection(-3, 2));
    CHECK_INT_EQ(model.document().tileAt(1u, 2u), 7u);
    CHECK_INT_EQ(model.document().tileAt(4u, 0u), 0u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().tileAt(4u, 0u), 7u);
    CHECK_FALSE(model.moveSelection(10, 0));

    CHECK_TRUE(model.setSelection(1u, 1u, 2u, 2u));
    CHECK_TRUE(model.cutSelection());
    CHECK_INT_EQ(model.document().tileAt(1u, 1u), 0u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().tileAt(1u, 1u), 7u);
    CHECK_TRUE(model.deleteSelection());
    CHECK_TRUE(model.undo());
}

TEST_CASE(ModelSelectionTransformsTilesShadowsAndCreatesStamp)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(5u, 5u, 16u, 16u, 0u));
    CHECK_TRUE(model.ensureTileAsset(2u, "Two"));
    CHECK_TRUE(model.ensureTileAsset(3u, "Three"));
    model.setSelectedTileId(2u);
    CHECK_TRUE(model.applyAt(1u, 1u));
    model.setSelectedTileId(3u);
    CHECK_TRUE(model.applyAt(2u, 1u));
    CHECK_TRUE(model.setSelectedShadowMask(ShadowMask_TopLeft));
    model.setTool(PaintTool::Shadow);
    CHECK_TRUE(model.applyAt(1u, 1u));
    model.setTool(PaintTool::Pencil);
    CHECK_TRUE(model.setSelection(1u, 1u, 2u, 1u));

    CHECK_TRUE(model.flipSelectionHorizontal());
    CHECK_INT_EQ(model.document().tileAt(1u, 1u), 3u);
    CHECK_INT_EQ(model.document().tileAt(2u, 1u), 2u);
    CHECK_INT_EQ(model.document().shadowMaskAt(2u, 1u), ShadowMask_TopRight);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().tileAt(1u, 1u), 2u);

    CHECK_TRUE(model.rotateSelectionClockwise());
    CHECK_INT_EQ(model.selection().width(), 1u);
    CHECK_INT_EQ(model.selection().height(), 2u);
    CHECK_INT_EQ(model.document().tileAt(1u, 1u), 3u);
    CHECK_INT_EQ(model.document().tileAt(1u, 2u), 2u);
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 2u), ShadowMask_TopRight);
    CHECK_TRUE(model.saveSelectionAsStamp(8u, "Rotated pair"));
    CHECK_NOT_NULL(model.document().tileStamp(8u));
    CHECK_INT_EQ(model.document().tileStamp(8u)->cells.size(), 2u);
    CHECK_TRUE(model.undo());
    CHECK_NULL(model.document().tileStamp(8u));
}

TEST_CASE(SelectionShadowQuadrantsFollowFlipAndRotation)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(3u, 3u, 16u, 16u, 0u));
    CHECK_TRUE(model.document().paintShadow(
        1u, 1u, ShadowMask_TopLeft | ShadowMask_BottomRight));
    CHECK_TRUE(model.setSelection(1u, 1u, 1u, 1u));
    CHECK_TRUE(model.flipSelectionHorizontal());
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 1u),
        ShadowMask_TopRight | ShadowMask_BottomLeft);
    CHECK_TRUE(model.flipSelectionVertical());
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 1u),
        ShadowMask_TopLeft | ShadowMask_BottomRight);
    CHECK_TRUE(model.rotateSelectionClockwise());
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 1u),
        ShadowMask_TopRight | ShadowMask_BottomLeft);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().shadowMaskAt(1u, 1u),
        ShadowMask_TopLeft | ShadowMask_BottomRight);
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
    CHECK_TRUE(model.relinkTileAtlasSources(
        {{1u, "Imported/Tilemaps/sheet_a1b2c3.png"}}));
    CHECK_TRUE(model.document().tileAtlas(1u)->sourcePath
               == "Imported/Tilemaps/sheet_a1b2c3.png");
    CHECK_FALSE(model.relinkTileAtlasSources({{9u, "missing.png"}}));
    CHECK_TRUE(model.undo());
    CHECK_TRUE(model.document().tileAtlas(1u)->sourcePath == "sheet.png");
    CHECK_TRUE(model.redo());
    CHECK_TRUE(model.document().tileAtlas(1u)->sourcePath
               == "Imported/Tilemaps/sheet_a1b2c3.png");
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

TEST_CASE(TerrainFillUsesSemanticRegionAndRecomputesVariants)
{
    TilemapDocument document;
    CHECK_TRUE(document.create(4u, 3u, 16u, 16u, 0u));
    TerrainDefinition grass;
    grass.terrainId = 7u;
    grass.name = "Grass";
    grass.fallbackTileId = 20u;
    grass.rules = {{TerrainNeighbor_East, TerrainNeighbor_East, 21u}};
    TerrainDefinition water;
    water.terrainId = 8u;
    water.name = "Water";
    water.fallbackTileId = 30u;
    CHECK_TRUE(document.setTerrainDefinition(grass));
    CHECK_TRUE(document.setTerrainDefinition(water));
    CHECK_TRUE(document.paint(0u, 0u, 5u));
    CHECK_TRUE(document.paint(1u, 0u, 5u));
    CHECK_TRUE(document.paint(1u, 1u, 5u));
    CHECK_TRUE(document.paint(2u, 0u, 9u));
    CHECK_TRUE(document.paint(3u, 0u, 5u));
    CHECK_TRUE(document.floodFillTerrain(0u, 0u, 7u) >= 3u);
    CHECK_INT_EQ(document.terrainAt(0u, 0u), 7u);
    CHECK_INT_EQ(document.terrainAt(1u, 0u), 7u);
    CHECK_INT_EQ(document.terrainAt(1u, 1u), 7u);
    CHECK_INT_EQ(document.tileAt(0u, 0u), 21u);
    CHECK_INT_EQ(document.tileAt(1u, 0u), 20u);
    CHECK_INT_EQ(document.terrainAt(3u, 0u), 0u);
    CHECK_INT_EQ(document.tileAt(3u, 0u), 5u);
    CHECK_INT_EQ(document.floodFillTerrain(0u, 0u, 7u), 0u);
    CHECK_TRUE(document.floodFillTerrain(0u, 0u, 8u) >= 3u);
    CHECK_INT_EQ(document.terrainAt(0u, 0u), 8u);
    CHECK_INT_EQ(document.terrainAt(1u, 1u), 8u);
    CHECK_INT_EQ(document.tileAt(0u, 0u), 30u);
    CHECK_INT_EQ(document.floodFillTerrain(3u, 0u, 99u), 0u);
    CHECK_INT_EQ(document.terrainAt(3u, 0u), 0u);
}

TEST_CASE(TerrainFillToolIsOneUndoStep)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(3u, 1u, 16u, 16u, 0u));
    model.setSelectedTileId(5u);
    model.setTool(PaintTool::Pencil);
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_TRUE(model.applyAt(1u, 0u));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Grass";
    terrain.fallbackTileId = 20u;
    CHECK_TRUE(model.setTerrainDefinition(terrain));
    model.setSelectedTerrainId(7u);
    model.setTool(PaintTool::TerrainFill);
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_INT_EQ(model.document().terrainAt(0u, 0u), 7u);
    CHECK_INT_EQ(model.document().terrainAt(1u, 0u), 7u);
    CHECK_INT_EQ(model.document().terrainAt(2u, 0u), 0u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().terrainAt(0u, 0u), 0u);
    CHECK_INT_EQ(model.document().tileAt(0u, 0u), 5u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().terrainAt(1u, 0u), 7u);
}

TEST_CASE(DuplicateLayerPreservesContentAndUndoHistory)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(2u, 2u, 16u, 16u, 0u));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Grass";
    terrain.fallbackTileId = 20u;
    CHECK_TRUE(model.setTerrainDefinition(terrain));
    model.setTool(PaintTool::Terrain);
    model.setSelectedTerrainId(7u);
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_TRUE(model.setLayerVisible(0u, false));
    const auto original = model.document().layers()[0];
    CHECK_TRUE(model.duplicateLayer(0u));
    CHECK_INT_EQ(model.document().layerCount(), 2u);
    CHECK_INT_EQ(model.document().activeLayerIndex(), 1u);
    CHECK_TRUE(model.document().layers()[1].name == "Ground Copy");
    CHECK_TRUE(model.document().layers()[1].tiles == original.tiles);
    CHECK_TRUE(model.document().layers()[1].terrainIds == original.terrainIds);
    CHECK_FALSE(model.document().layers()[1].visible);
    CHECK_TRUE(model.duplicateLayer(0u));
    CHECK_TRUE(model.document().layers()[1].name == "Ground Copy 2");
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().layerCount(), 2u);
    CHECK_TRUE(model.undo());
    CHECK_INT_EQ(model.document().layerCount(), 1u);
    CHECK_TRUE(model.redo());
    CHECK_INT_EQ(model.document().layerCount(), 2u);
    CHECK_TRUE(model.document().layers()[1].terrainIds == original.terrainIds);
    CHECK_FALSE(model.duplicateLayer(99u));
}

TEST_CASE(DuplicateLayerHonorsLayerBudgetWithoutMutation)
{
    TilemapDocument document;
    CHECK_TRUE(document.create(1u, 1u, 16u, 16u, 0u));
    for (size_t index = 1u;
         index < TilemapDocument::kMaxLayerCount; ++index) {
        CHECK_TRUE(document.addLayer("Layer " + std::to_string(index + 1u)));
    }
    const auto before = document.snapshot();
    CHECK_FALSE(document.duplicateLayer(0u));
    CHECK_TRUE(document.snapshot() == before);
}

TEST_CASE(ResizeHonorsLayerCellBudgetWithoutMutation)
{
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(2u, 2u, 16u, 16u, 0u));
    for (size_t index = 1u; index < TilemapDocument::kMaxLayerCount; ++index) {
        CHECK_TRUE(model.document().addLayer("Layer " + std::to_string(index + 1u)));
    }
    const auto before = model.document().snapshot();
    CHECK_FALSE(model.resizeMap(513u, 513u, 16u, 16u, 0u));
    CHECK_TRUE(model.document().snapshot() == before);
    CHECK_TRUE(model.resizeMap(3u, 3u, 16u, 16u, 0u));
    CHECK_INT_EQ(model.document().layerCount(), TilemapDocument::kMaxLayerCount);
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

TEST_CASE(TiledMapImportExportPreservesLayersAssetsAndRowOrder)
{
    const char* inputPath = "ay2d_tiled_import.tmj";
    const char* outputPath = "ay2d_tiled_export.tmj";
    {
        std::ofstream output(inputPath, std::ios::binary | std::ios::trunc);
        output << R"json({
  "type":"map", "orientation":"orthogonal",
  "width":2, "height":2, "tilewidth":16, "tileheight":16,
  "tilesets":[{
    "firstgid":1, "name":"Forest", "image":"sheet.png",
    "imagewidth":32, "imageheight":32, "tilewidth":16,
    "tileheight":16, "tilecount":4, "columns":2,
    "tiles":[
      {"id":0,"class":"Grass","properties":[
        {"name":"ayTileId","type":"string","value":"10"},
        {"name":"ayCollisionFlags","type":"string","value":"5"}],
       "animation":[{"tileid":1,"duration":120}]},
      {"id":1,"properties":[{"name":"ayTileId","type":"string","value":"11"}]},
      {"id":2,"properties":[{"name":"ayTileId","type":"string","value":"12"}]},
      {"id":3,"properties":[{"name":"ayTileId","type":"string","value":"13"}]}
    ]
  }],
  "layers":[
    {"id":1,"name":"Ground","type":"tilelayer","visible":true,
     "width":2,"height":2,"data":[1,2,3,4]},
    {"id":2,"name":"Above","type":"tilelayer","visible":false,
     "width":2,"height":2,"data":[0,4,0,1]}
  ]
})json";
    }

    TilemapEditorModel model;
    std::vector<std::string> warnings;
    std::string error;
    CHECK_TRUE(model.importTiledMap(inputPath, &warnings, &error));
    CHECK_TRUE(error.empty());
    CHECK_TRUE(warnings.empty());
    CHECK_INT_EQ(model.document().layerCount(), 2u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 0u), 12u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 1u, 0u), 13u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 1u), 10u);
    CHECK_FALSE(model.document().layers()[1].visible);
    CHECK_INT_EQ(model.document().collisionFlagsFor(10u), 5u);
    CHECK_INT_EQ(model.document().animations().at(10u)[0].tileId, 11u);
    CHECK_TRUE(model.document().tileAsset(10u)->name == "Grass");

    CHECK_TRUE(model.document().paintShadow(1u, 1u, ShadowMask_All));
    CHECK_TRUE(model.setShadowColor(0x10203080u));
    CHECK_TRUE(model.exportTiledMap(outputPath, &warnings, &error));
    CHECK_TRUE(error.empty());

    TilemapEditorModel roundTrip;
    CHECK_TRUE(roundTrip.importTiledMap(outputPath, &warnings, &error));
    CHECK_INT_EQ(roundTrip.document().tileAtLayer(0u, 0u, 0u), 12u);
    CHECK_INT_EQ(roundTrip.document().tileAtLayer(0u, 1u, 1u), 11u);
    CHECK_INT_EQ(roundTrip.document().shadowMaskAt(1u, 1u), ShadowMask_All);
    CHECK_INT_EQ(roundTrip.document().shadowColor(), 0x10203080u);
    CHECK_INT_EQ(roundTrip.document().collisionFlagsFor(10u), 5u);

    std::remove(inputPath);
    std::remove(outputPath);
}

TEST_SUITE_END

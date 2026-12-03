#include <AY2DEditor/TilemapEditorModel.h>
#include <AY2DEditor/TileAtlasImportModel.h>
#include <AY2DEditor/TiledMapExchange.h>
#include <AYTest.h>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

using namespace ayt::ay2d::editor;

namespace {

constexpr const char* kMapPath = "ay2d_tiled_codec.tmj";

void writeFile(const std::filesystem::path& path, std::string_view text)
{
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(text.data(), static_cast<std::streamsize>(text.size()));
}

std::string mapJson(std::string_view layerFields,
                    std::string_view tilesetFields = {})
{
    const std::string tileset = tilesetFields.empty()
        ? R"({"firstgid":1,"name":"Grid","image":"grid.png","imagewidth":32,"imageheight":32,"tilewidth":16,"tileheight":16,"tilecount":4,"columns":2})"
        : std::string(tilesetFields);
    return std::string(R"({"orientation":"orthogonal","width":2,"height":2,"tilewidth":16,"tileheight":16,"tilesets":[)")
        + tileset + R"(],"layers":[{"type":"tilelayer","name":"Ground","width":2,"height":2,)"
        + std::string(layerFields) + "}]}";
}

bool importFrom(std::string_view json, TilemapEditorModel& model,
                std::string& error, std::vector<std::string>& warnings)
{
    writeFile(kMapPath, json);
    return model.importTiledMap(kMapPath, &warnings, &error);
}

void checkFourCells(const TilemapEditorModel& model)
{
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 1u), 1u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 1u, 1u), 2u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 0u), 3u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 1u, 0u), 4u);
}

} // namespace

TEST_SUITE(TiledMapExchangeTests)

TEST_CASE(ArrayCsvBase64ZlibAndGzipProduceEqualCells)
{
    const std::vector<std::string> fields = {
        R"("data":[1,2,3,4])",
        R"("encoding":"csv","data":[1,2,3,4])",
        R"("encoding":"csv","data":"1, 2,\n3,4,\n")",
        R"("encoding":"base64","data":"AQAAAAIAAAADAAAABAAAAA==")",
        R"("encoding":"base64","data":"AQAAAAIAAAAD\nAAAABAAAAA==")",
        R"("encoding":"base64","compression":"zlib","data":"eJxjZGBgYAJiZiBmAWIAAGAACw==")",
        R"("encoding":"base64","compression":"gzip","data":"H4sIAAAAAAAC/2NkYGBgAmJmIGYBYgDv1AWvEAAAAA==")",
    };
    for (const std::string& field : fields) {
        TilemapEditorModel model;
        std::string error;
        std::vector<std::string> warnings;
        CHECK_TRUE(importFrom(mapJson(field), model, error, warnings));
        CHECK_TRUE(error.empty());
        CHECK_TRUE(warnings.empty());
        checkFourCells(model);
    }
    std::remove(kMapPath);
}

TEST_CASE(ImportWarnsWhenLayerOffsetsOrOpacityAreNotRepresentable)
{
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(importFrom(mapJson(R"("data":[1,2,3,4],"offsetx":0,"offsety":0,"opacity":1)"),
                     model, error, warnings));
    CHECK(warnings.empty());

    auto map = nlohmann::json::parse(mapJson(R"("data":[1,2,3,4],"offsety":4)"));
    auto layers = std::move(map["layers"]);
    map["layers"] = nlohmann::json::array({{
        {"type", "group"}, {"name", "Art"}, {"offsetx", 10.5},
        {"opacity", 0.5}, {"layers", std::move(layers)},
    }});
    CHECK(importFrom(map.dump(), model, error, warnings));
    CHECK(error.empty());
    CHECK_INT_EQ(2u, warnings.size());
    if (warnings.size() == 2u) {
        CHECK(warnings[0].find("offset") != std::string::npos);
        CHECK(warnings[1].find("opacity") != std::string::npos);
    }
    checkFourCells(model);
}

TEST_CASE(OrthogonalGidClearsRetainedHexRotationBit)
{
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(mapJson(
        R"("data":[268435457,2147483650,3,4])"),
        model, error, warnings));
    CHECK_TRUE(error.empty());
    CHECK_INT_EQ(warnings.size(), 1u);
    checkFourCells(model);
    std::remove(kMapPath);
}

TEST_CASE(SparseGridWithCompactAuthoredIdsRoundTripsAfterTransparentCellIsSkipped)
{
    TilemapDocument document;
    CHECK(document.create(2, 1, 16, 16, 0));
    TileAtlasImportRequest request;
    request.atlasId = 1;
    request.firstTileId = 2;
    request.name = "Sparse";
    request.sourcePath = "atlas.png";
    request.imageWidth = 48;
    request.imageHeight = request.tileWidth = request.tileHeight = 16;
    std::vector<uint8_t> pixels(48 * 16 * 4, 255);
    for (unsigned row = 0; row < 16; ++row) {
        for (unsigned col = 16; col < 32; ++col) {
            pixels[(row * 48 + col) * 4 + 3] = 0;
        }
    }
    const auto plan = planTileAtlasImport(request, pixels);
    CHECK(plan);
    CHECK(plan.tiles.size() == 2);
    CHECK(document.importTileAtlas(plan.source, plan.folder, plan.tiles));
    CHECK(document.paint(0, 0, 2));
    CHECK(document.paint(1, 0, 3));

    TiledMapExchangeReport report;
    std::string error;
    CHECK(exportTiledMapDocument(document, kMapPath, &report, &error));
    TilemapDocument reloaded;
    CHECK(importTiledMapDocument(kMapPath, reloaded, &report, &error));
    CHECK(error.empty());
    CHECK(report.warnings.empty());
    CHECK(reloaded.tileAt(0, 0) == 2);
    CHECK(reloaded.tileAt(1, 0) == 3);
    CHECK(reloaded.tileAsset(2) && reloaded.tileAsset(2)->sourceX == 0);
    CHECK(reloaded.tileAsset(3) && reloaded.tileAsset(3)->sourceX == 32);
    CHECK(reloaded.tileAsset(4) && reloaded.tileAsset(4)->sourceX == 16);
    std::remove(kMapPath);
}

TEST_CASE(ExplicitTiledIdsAreReservedBeforeAnyTilesetAssignsDefaults)
{
    const std::string grid = R"({"firstgid":1,"name":"Grid","image":"grid.png","imagewidth":32,"imageheight":16,"tilewidth":16,"tileheight":16,"tilecount":2,"columns":2})";
    const std::string reserved = R"({"firstgid":3,"name":"Explicit","image":"explicit.png","imagewidth":16,"imageheight":16,"tilewidth":16,"tileheight":16,"tilecount":1,"columns":1,"tiles":[{"id":0,"properties":[{"name":"ayTileId","type":"int","value":1}]}]})";
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK(importFrom(mapJson(R"("data":[1,2,3,0])", grid + "," + reserved),
                     model, error, warnings));
    CHECK(model.document().tileAt(0, 1) == 4);
    CHECK(model.document().tileAt(1, 1) == 2);
    CHECK(model.document().tileAt(0, 0) == 1);

    auto duplicate = reserved;
    const std::string_view entry = R"("firstgid":3)";
    duplicate.replace(duplicate.find(entry), entry.size(), R"("firstgid":4)");
    CHECK(!importFrom(mapJson(R"("data":[1,2,3,4])", grid + "," + reserved + "," + duplicate),
                      model, error, warnings));
    CHECK(error.find("same AY Tile ID") != std::string::npos);
    CHECK(model.document().tileAt(0, 1) == 4);
    std::remove(kMapPath);
}

TEST_CASE(EncodedInfiniteChunkUsesLayerEncoding)
{
    const std::string json = mapJson(
        R"("encoding":"base64","compression":"zlib","chunks":[{"x":0,"y":0,"width":2,"height":2,"data":"eJxjZGBgYAJiZiBmAWIAAGAACw=="}])");
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(json, model, error, warnings));
    checkFourCells(model);
    std::remove(kMapPath);
}

TEST_CASE(ChunkEncodingOverridesLayerAndAllowsSparseCells)
{
    const std::string json = mapJson(
        R"("encoding":"csv","chunks":[{"x":1,"y":0,"width":1,"height":2,"encoding":"base64","data":"AQAAAAMAAAA="}])");
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(json, model, error, warnings));
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 1u), 0u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 1u, 1u), 1u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 0u), 0u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 1u, 0u), 3u);
    std::remove(kMapPath);
}

TEST_CASE(ExternalTsxCarriesTilePropertiesAndAnimation)
{
    const std::filesystem::path directory = "ay2d_tiled_tsx";
    std::filesystem::create_directory(directory);
    writeFile(directory / "tiles.tsx", R"(<tileset name="External" tilewidth="16" tileheight="16" tilecount="4" columns="2">
<image source="tiles&amp;props.png" width="32" height="32"/>
<tile id="0" class="Ground"><properties><property name="ayTileId" type="string" value="10"/><property name="ayCollisionFlags" type="string" value="5"/></properties><animation><frame tileid="1" duration="120"/></animation></tile>
<tile id="1"><properties><property name="ayTileId" type="int" value="11"/></properties></tile>
<tile id="2"><objectgroup><object id="1"/></objectgroup></tile>
</tileset>)");
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(mapJson(R"("data":[1,2,3,4])",
        R"({"firstgid":1,"source":"ay2d_tiled_tsx/tiles.tsx"})"),
        model, error, warnings));
    CHECK_TRUE(error.empty());
    CHECK_TRUE(warnings.empty());
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 0u, 1u), 10u);
    CHECK_INT_EQ(model.document().tileAtLayer(0u, 1u, 1u), 11u);
    CHECK_INT_EQ(model.document().collisionFlagsFor(10u), 5u);
    CHECK_INT_EQ(model.document().collisionFlagsFor(3u), 1u);
    CHECK_TRUE(model.document().tileAsset(10u)->name == "Ground");
    CHECK_INT_EQ(model.document().animations().at(10u)[0].tileId, 11u);
    CHECK_INT_EQ(model.document().animations().at(10u)[0].durationMs, 120u);
    CHECK_TRUE(model.document().tileAtlases().begin()->second.sourcePath.find(
        "ay2d_tiled_tsx") != std::string::npos);
    CHECK_TRUE(model.document().tileAtlases().begin()->second.sourcePath.find(
        "tiles&props.png") != std::string::npos);
    const char* exportPath = "ay2d_tiled_tsx_roundtrip.tmj";
    CHECK_TRUE(model.exportTiledMap(exportPath, &warnings, &error));
    TilemapEditorModel roundTrip;
    CHECK_TRUE(roundTrip.importTiledMap(exportPath, &warnings, &error));
    CHECK_INT_EQ(roundTrip.document().tileAtLayer(0u, 0u, 1u), 10u);
    CHECK_INT_EQ(roundTrip.document().collisionFlagsFor(10u), 5u);
    CHECK_INT_EQ(roundTrip.document().animations().at(10u)[0].tileId, 11u);
    std::remove(exportPath);
    std::remove(kMapPath);
    std::filesystem::remove_all(directory);
}

TEST_CASE(StandaloneTsxMergesAssetsWithoutReplacingMapAndUndoesAsOneStep)
{
    const std::filesystem::path directory = "ay2d_standalone_tsx";
    std::filesystem::create_directory(directory);
    writeFile(directory / "tiles.tsx", R"(<tileset name="Imported" tilewidth="16" tileheight="16" tilecount="2" columns="2"><image source="sheet.png" width="32" height="16"/><tile id="0" class="Wall"><properties><property name="ayTileId" type="int" value="10"/><property name="ayCollisionFlags" type="int" value="5"/></properties><animation><frame tileid="1" duration="90"/></animation></tile><tile id="1" class="Water"><properties><property name="ayTileId" type="int" value="11"/></properties></tile></tileset>)");
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(3u, 2u, 16u, 16u, 0u));
    CHECK_TRUE(model.ensureTileAsset(10u, "Existing"));
    model.setSelectedTileId(10u);
    CHECK_TRUE(model.applyAt(0u, 0u));
    CHECK_TRUE(model.save((directory / "map.tls").string()));
    const auto before = model.document().snapshot();
    std::vector<std::string> warnings;
    std::string error;
    CHECK_TRUE(model.importTiledTileset(
        (directory / "tiles.tsx").string(), &warnings, &error));
    CHECK_TRUE(error.empty());
    CHECK_FALSE(warnings.empty());
    CHECK_INT_EQ(model.document().cols(), 3u);
    CHECK_INT_EQ(model.document().tileAt(0u, 0u), 10u);
    CHECK_TRUE(model.document().tileAsset(10u)->name == "Existing");
    CHECK_TRUE(model.document().tileAsset(2u)->name == "Wall");
    CHECK_TRUE(model.document().tileAsset(2u)->folder == "Tiles/tiles");
    CHECK_INT_EQ(model.document().collisionFlagsFor(2u), 5u);
    CHECK_INT_EQ(model.document().animations().at(2u)[0].tileId, 11u);
    CHECK_TRUE(model.document().tileAtlas(
        model.document().tileAsset(2u)->atlasId)->sourcePath.find(
            "sheet.png") != std::string::npos);
    CHECK_TRUE(model.save());
    CHECK_TRUE(model.undo());
    CHECK_TRUE(model.document().snapshot() == before);
    CHECK_TRUE(model.redo());
    CHECK_TRUE(model.document().tileAsset(2u) != nullptr);
    std::filesystem::remove_all(directory);
}

TEST_CASE(StandaloneJsonCollectionMergesRegionsAndMalformedSourceIsAtomic)
{
    const std::filesystem::path directory = "ay2d_standalone_collection";
    std::filesystem::create_directory(directory);
    writeFile(directory / "props.tsj", R"({"name":"Props","tilewidth":16,"tileheight":16,"tilecount":2,"columns":0,"tiles":[{"id":0,"class":"A","image":"images/a.png","imagewidth":16,"imageheight":16,"animation":[{"tileid":3,"duration":80}]},{"id":3,"class":"B","image":"images/b.png","imagewidth":16,"imageheight":16}]})");
    writeFile(directory / "broken.tsx", "<tileset><image source='broken.png'></tileset");
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(2u, 2u, 16u, 16u, 0u));
    std::vector<std::string> warnings;
    std::string error;
    CHECK_TRUE(model.importTiledTileset(
        (directory / "props.tsj").string(), &warnings, &error));
    CHECK_INT_EQ(model.document().tileAtlases().size(), 2u);
    CHECK_TRUE(model.document().tileAtlas(
        model.document().tileAsset(2u)->atlasId)->layout
            == TileAtlasLayout::Regions);
    CHECK_INT_EQ(model.document().animations().at(2u)[0].tileId, 4u);
    CHECK_TRUE(model.importTiledTileset(
        (directory / "props.tsj").string(), &warnings, &error));
    CHECK_TRUE(model.document().tileAsset(3u)->folder == "Tiles/props 2");
    CHECK_INT_EQ(model.document().animations().at(3u)[0].tileId, 5u);
    CHECK_INT_EQ(model.document().tileAtlases().size(), 4u);
    const auto before = model.document().snapshot();
    CHECK_FALSE(model.importTiledTileset(
        (directory / "broken.tsx").string(), &warnings, &error));
    CHECK_FALSE(error.empty());
    CHECK_TRUE(model.document().snapshot() == before);
    std::filesystem::remove_all(directory);
}

TEST_CASE(ImageCollectionPreservesSparseIdsRegionsAndAnimation)
{
    const std::string collection = R"({"firstgid":1,"name":"Props","tilewidth":16,"tileheight":16,"tilecount":2,"columns":0,"tiles":[{"id":0,"class":"Wall","image":"a.png","imagewidth":32,"imageheight":16,"x":16,"y":0,"width":16,"height":16,"properties":[{"name":"ayTileId","value":"10"},{"name":"ayCollisionFlags","value":"5"}],"animation":[{"tileid":3,"duration":120}]},{"id":3,"class":"Lamp","image":"b.png","imagewidth":32,"imageheight":32,"x":0,"y":16,"width":16,"height":16,"properties":[{"name":"ayTileId","value":"13"}]}]})";
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(mapJson(R"("data":[1,4,0,4])", collection),
        model, error, warnings));
    CHECK_TRUE(error.empty());
    CHECK_TRUE(warnings.empty());
    const auto& document = model.document();
    CHECK_INT_EQ(document.tileAtLayer(0u, 0u, 1u), 10u);
    CHECK_INT_EQ(document.tileAtLayer(0u, 1u, 1u), 13u);
    CHECK_INT_EQ(document.collisionFlagsFor(10u), 5u);
    CHECK_INT_EQ(document.tileAtlases().size(), 2u);
    CHECK_INT_EQ(document.tileAsset(10u)->sourceX, 16u);
    CHECK_INT_EQ(document.tileAsset(13u)->sourceY, 16u);
    CHECK_TRUE(document.tileAtlas(document.tileAsset(10u)->atlasId)->layout
        == TileAtlasLayout::Regions);
    CHECK_INT_EQ(document.animations().at(10u)[0].tileId, 13u);

    const char* exportPath = "ay2d_collection_roundtrip.tmj";
    CHECK_TRUE(model.exportTiledMap(exportPath, &warnings, &error));
    CHECK_FALSE(warnings.empty());
    {
        std::ifstream exportedFile(exportPath, std::ios::binary);
        const nlohmann::json exported = nlohmann::json::parse(exportedFile);
        CHECK_INT_EQ(exported.at("tilesets").size(), 1u);
        const auto& exportedCollection = exported.at("tilesets").at(0);
        CHECK_INT_EQ(exportedCollection.at("columns").get<uint32_t>(), 0u);
        CHECK_INT_EQ(exportedCollection.at("tiles").size(), 2u);
        CHECK_INT_EQ(exportedCollection.at("tiles").at(0).at("x").get<uint32_t>(), 16u);
        CHECK_TRUE(exportedCollection.at("tiles").at(0).at("image")
            .get<std::string>().find("a.png") != std::string::npos);
    }
    TilemapEditorModel roundTrip;
    CHECK_TRUE(roundTrip.importTiledMap(exportPath, &warnings, &error));
    CHECK_INT_EQ(roundTrip.document().tileAtLayer(0u, 0u, 1u), 10u);
    CHECK_INT_EQ(roundTrip.document().tileAtLayer(0u, 1u, 1u), 13u);
    CHECK_INT_EQ(roundTrip.document().collisionFlagsFor(10u), 5u);
    CHECK_INT_EQ(roundTrip.document().animations().at(10u)[0].tileId, 13u);
    CHECK_INT_EQ(roundTrip.document().tileAsset(10u)->sourceX, 16u);
    std::remove(exportPath);
    std::remove(kMapPath);
}

TEST_CASE(ExternalCollectionImagesResolveBesideTsxAndTsj)
{
    const std::filesystem::path directory = "ay2d_tiled_collection";
    std::filesystem::create_directory(directory);
    writeFile(directory / "tiles.tsx", R"(<tileset name="External" tilewidth="16" tileheight="16" tilecount="2" columns="0"><tile id="0" class="A"><image source="images/a.png" width="16" height="16"/><animation><frame tileid="1" duration="80"/></animation></tile><tile id="1" class="B"><image source="images/b.png" width="16" height="16"/></tile></tileset>)");
    writeFile(directory / "tiles.tsj", R"({"name":"External","tilewidth":16,"tileheight":16,"tilecount":2,"columns":0,"tiles":[{"id":0,"image":"images/a.png","imagewidth":16,"imageheight":16},{"id":1,"image":"images/b.png","imagewidth":16,"imageheight":16}]})");
    for (const char* source : {
            "ay2d_tiled_collection/tiles.tsx",
            "ay2d_tiled_collection/tiles.tsj"}) {
        TilemapEditorModel model;
        std::string error;
        std::vector<std::string> warnings;
        const std::string entry = std::string("{\"firstgid\":1,\"source\":\"")
            + source + "\"}";
        CHECK_TRUE(importFrom(mapJson(R"("data":[1,2,0,0])", entry),
            model, error, warnings));
        CHECK_TRUE(error.empty());
        CHECK_TRUE(model.document().tileAtlases().begin()->second.sourcePath.find(
            "ay2d_tiled_collection") != std::string::npos);
        CHECK_TRUE(model.document().tileAtlases().begin()->second.sourcePath.find(
            "images") != std::string::npos);
        if (std::string_view(source).ends_with(".tsx")) {
            CHECK_INT_EQ(model.document().animations().at(1u)[0].tileId, 2u);
        }
    }
    std::remove(kMapPath);
    std::filesystem::remove_all(directory);
}

TEST_CASE(GridAndCollectionShareMapAndRepeatedCollectionImage)
{
    const std::string tilesets = R"({"firstgid":1,"name":"Ground","image":"grid.png","imagewidth":16,"imageheight":16,"tilewidth":16,"tileheight":16,"tilecount":1,"columns":1},{"firstgid":2,"name":"Items","tilewidth":16,"tileheight":16,"tilecount":2,"columns":0,"tiles":[{"id":0,"image":"items.png","imagewidth":32,"imageheight":16,"x":0,"width":16,"height":16},{"id":1,"image":"items.png","imagewidth":32,"imageheight":16,"x":16,"width":16,"height":16}]})";
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(mapJson(R"("data":[1,2,3,0])", tilesets),
        model, error, warnings));
    CHECK_TRUE(error.empty());
    CHECK_INT_EQ(model.document().tileAtlases().size(), 2u);
    CHECK_TRUE(model.document().tileAsset(2u)->atlasId
        == model.document().tileAsset(3u)->atlasId);
    const char* exportPath = "ay2d_mixed_tilesets.tmj";
    CHECK_TRUE(model.exportTiledMap(exportPath, &warnings, &error));
    TilemapEditorModel roundTrip;
    CHECK_TRUE(roundTrip.importTiledMap(exportPath, &warnings, &error));
    CHECK_INT_EQ(roundTrip.document().tileAtLayer(0u, 0u, 1u), 1u);
    CHECK_INT_EQ(roundTrip.document().tileAtLayer(0u, 1u, 1u), 2u);
    CHECK_INT_EQ(roundTrip.document().tileAtLayer(0u, 0u, 0u), 3u);
    CHECK_INT_EQ(roundTrip.document().tileAtlases().size(), 2u);
    std::remove(exportPath);
    std::remove(kMapPath);
}

#ifdef _WIN32
TEST_CASE(CrossVolumeCollectionExportKeepsAbsoluteImagePath)
{
    const char* path = "ay2d_cross_volume_collection.tmj";
    const char currentDrive = std::filesystem::absolute(path)
        .root_name().string().front();
    const char otherDrive = currentDrive == 'Z' || currentDrive == 'z'
        ? 'Y' : 'Z';
    const std::string imagePath = std::string(1u, otherDrive)
        + ":/ay2d_cross_volume_collection.png";
    TilemapEditorModel model;
    CHECK_TRUE(model.newDocument(1u, 1u, 16u, 16u));
    TileAtlasSource source;
    source.atlasId = 9u;
    source.name = "cross-volume";
    source.sourcePath = imagePath;
    source.imageWidth = 16u;
    source.imageHeight = 16u;
    source.layout = TileAtlasLayout::Regions;
    CHECK_TRUE(model.importTileAtlas(source, "Tiles", {
        {9u, "Cross-volume tile", 0u, 0u, 16u, 16u, 0u}}));
    CHECK_TRUE(model.document().paint(0u, 0u, 9u));

    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(model.exportTiledMap(path, &warnings, &error));
    std::ifstream exportedFile(path, std::ios::binary);
    const nlohmann::json exported = nlohmann::json::parse(exportedFile);
    const auto& tile = exported.at("tilesets").at(0).at("tiles").at(0);
    CHECK_TRUE(tile.at("image").get<std::string>() == imagePath);
    std::remove(path);
}
#endif

TEST_CASE(InvalidImageCollectionKeepsExistingDocument)
{
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(mapJson(R"("data":[1,2,3,4])"),
        model, error, warnings));
    const auto before = model.document().snapshot();
    const std::vector<std::string> invalid = {
        R"({"firstgid":1,"name":"Bad","tilewidth":16,"tileheight":16,"tilecount":1,"columns":0,"tiles":[{"id":0,"image":"a.png","imagewidth":16,"imageheight":16,"x":8,"width":16}]})",
        R"({"firstgid":1,"name":"Bad","tilewidth":16,"tileheight":16,"tilecount":1,"columns":0,"tiles":[{"id":0,"image":"a.png","imagewidth":16,"imageheight":16},{"id":0,"image":"b.png","imagewidth":16,"imageheight":16}]})",
        R"({"firstgid":1,"name":"Bad","tilewidth":16,"tileheight":16,"tilecount":1,"columns":0,"tiles":[{"id":0,"image":"a.png","imagewidth":16,"imageheight":16,"animation":[{"tileid":2,"duration":90}]}]})",
        R"({"firstgid":536870911,"name":"Bad","tilewidth":16,"tileheight":16,"tilecount":1,"columns":0,"tiles":[{"id":1,"image":"a.png","imagewidth":16,"imageheight":16}]})",
        R"({"firstgid":1,"name":"Bad","tilewidth":16,"tileheight":16,"tilecount":2,"columns":0,"tiles":[{"id":0,"image":"a.png","imagewidth":16,"imageheight":16}]})",
    };
    for (size_t index = 0u; index < invalid.size(); ++index) {
        const std::string_view data = index + 1u == invalid.size()
            ? R"("data":[2,2,2,2])" : R"("data":[1,1,1,1])";
        CHECK_FALSE(importFrom(mapJson(data, invalid[index]),
            model, error, warnings));
        CHECK_FALSE(error.empty());
        CHECK_TRUE(model.document().snapshot() == before);
    }
    std::remove(kMapPath);
}

TEST_CASE(MalformedEncodedLayerDoesNotReplaceDocument)
{
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(mapJson(R"("data":[1,2,3,4])"), model, error, warnings));
    const auto before = model.document().snapshot();
    const std::vector<std::string> invalid = {
        R"("encoding":"csv","data":"1,2,3")",
        R"("encoding":"csv","data":"1,-2,3,4")",
        R"("encoding":"base64","data":"AQAAAAIAAAADAAAABAAAAA=A")",
        R"("encoding":"base64","data":"AQAAAAIAAAADAAA=")",
        R"("encoding":"base64","compression":"zlib","data":"eJxjZGBgYAJiZiAGAAA0AAc=")",
        R"("encoding":"base64","compression":"zlib","data":"eJxjZGBgYAJiZiBmAWIAAGAAC2p1bms=")",
        R"("encoding":"base64","compression":"gzip","data":"H4sIAAAAAAAC/2NkYGBgAmJmIGYBYgDv1AWvEAAAAQ==")",
        R"("encoding":"base64","compression":"zlib","data":"eJxjZGBgYAJiZiBmAWIAAGAACw==AA==")",
        R"("encoding":"base64","compression":"zstd","data":"AQAAAAIAAAADAAAABAAAAA==")",
        R"("data":[1,2,3])",
        R"("data":[1,2,3,-1])",
        R"("data":[1,2,3,4294967296])",
    };
    for (const std::string& field : invalid) {
        CHECK_FALSE(importFrom(mapJson(field), model, error, warnings));
        CHECK_FALSE(error.empty());
        CHECK_TRUE(model.document().snapshot() == before);
    }
    std::remove(kMapPath);
}

TEST_CASE(InvalidTsxAndOversizedTilesetKeepExistingMap)
{
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(mapJson(R"("data":[1,2,3,4])"), model, error, warnings));
    const auto before = model.document().snapshot();
    const std::filesystem::path directory = "ay2d_tiled_bad_tsx";
    std::filesystem::create_directory(directory);
    writeFile(directory / "tiles.tsx", "<tileset><image source='grid.png'></tileset");
    CHECK_FALSE(importFrom(mapJson(R"("data":[1,2,3,4])",
        R"({"firstgid":1,"source":"ay2d_tiled_bad_tsx/tiles.tsx"})"),
        model, error, warnings));
    CHECK_FALSE(error.empty());
    CHECK_TRUE(model.document().snapshot() == before);
    CHECK_FALSE(importFrom(mapJson(R"("data":[1,2,3,4])",
        R"({"firstgid":536870911,"name":"Grid","image":"grid.png","imagewidth":32,"imageheight":32,"tilewidth":16,"tileheight":16,"tilecount":4,"columns":2})"),
        model, error, warnings));
    CHECK_FALSE(error.empty());
    CHECK_TRUE(model.document().snapshot() == before);
    CHECK_FALSE(importFrom(mapJson(R"("data":[1,2,3,4])",
        R"({"firstgid":1,"name":"Grid","image":"grid.png","imagewidth":16,"imageheight":16,"tilewidth":16,"tileheight":16,"tilecount":4,"columns":2})"),
        model, error, warnings));
    CHECK_FALSE(error.empty());
    CHECK_TRUE(model.document().snapshot() == before);
    std::remove(kMapPath);
    std::filesystem::remove_all(directory);
}

TEST_CASE(OverlappingGidsAndChunkCoordinateOverflowAreRejected)
{
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(mapJson(R"("data":[1,2,3,4])"), model, error, warnings));
    const auto before = model.document().snapshot();
    const std::string overlap = R"({"orientation":"orthogonal","width":2,"height":2,"tilewidth":16,"tileheight":16,"tilesets":[{"firstgid":1,"name":"A","image":"a.png","imagewidth":32,"imageheight":32,"tilewidth":16,"tileheight":16,"tilecount":4,"columns":2},{"firstgid":3,"name":"B","image":"b.png","imagewidth":32,"imageheight":32,"tilewidth":16,"tileheight":16,"tilecount":4,"columns":2}],"layers":[{"type":"tilelayer","width":2,"height":2,"data":[1,2,3,4]}]})";
    CHECK_FALSE(importFrom(overlap, model, error, warnings));
    CHECK_FALSE(error.empty());
    CHECK_TRUE(model.document().snapshot() == before);
    const std::string overflow = mapJson(
        R"("chunks":[{"x":4294967295,"y":0,"width":2,"height":2,"data":[1,2,3,4]}])");
    CHECK_FALSE(importFrom(overflow, model, error, warnings));
    CHECK_FALSE(error.empty());
    CHECK_TRUE(model.document().snapshot() == before);
    std::remove(kMapPath);
}

TEST_CASE(DirectImportFailurePreservesDestination)
{
    TilemapDocument document;
    CHECK_TRUE(document.create(1u, 1u, 16u, 16u, 0u));
    CHECK_TRUE(document.paint(0u, 0u, 77u));
    const auto before = document.snapshot();
    writeFile(kMapPath, mapJson(
        R"("encoding":"base64","compression":"gzip","data":"H4sIAAAAAAAC/2NkYGBgAmJmIGYBYgDv1AWvEAAAAQ==")"));
    std::string error;
    CHECK_FALSE(importTiledMapDocument(kMapPath, document, nullptr, &error));
    CHECK_FALSE(error.empty());
    CHECK_TRUE(document.snapshot() == before);
    std::remove(kMapPath);
}

TEST_CASE(AyTerrainAndStampMetadataRoundTripAndTiledEdits)
{
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(mapJson(R"("data":[1,2,3,4])"),
        model, error, warnings));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Coast";
    terrain.fallbackTileId = 1u;
    terrain.rules = {{TerrainNeighbor_East, TerrainNeighbor_East, 2u}};
    CHECK_TRUE(model.document().setTerrainDefinition(terrain));
    CHECK_TRUE(model.document().paintTerrain(0u, 0u, 7u));
    CHECK_TRUE(model.document().paintTerrain(1u, 0u, 7u));
    CHECK_TRUE(model.document().addLayer("Decor"));
    CHECK_TRUE(model.document().setActiveLayer(1u));
    CHECK_TRUE(model.document().paintTerrain(1u, 1u, 7u));
    TileStampDefinition stamp;
    stamp.stampId = 3u;
    stamp.name = "Gate";
    stamp.cells = {{0, 0, 3u}, {1, 0, 4u}};
    CHECK_TRUE(model.document().setTileStamp(stamp));

    const char* exportPath = "ay2d_tiled_editor_metadata.tmj";
    CHECK_TRUE(model.exportTiledMap(exportPath, &warnings, &error));
    CHECK_TRUE(error.empty());
    CHECK_TRUE(warnings.empty());
    nlohmann::json tiled;
    {
        std::ifstream input(exportPath);
        input >> tiled;
    }
    CHECK_TRUE(tiled.at("layers")[0].contains("properties"));
    CHECK_TRUE(tiled.at("layers")[1].contains("properties"));
    CHECK_INT_EQ(tiled.at("layers")[0].at("data").size(), 4u);

    TilemapEditorModel roundTrip;
    CHECK_TRUE(roundTrip.importTiledMap(exportPath, &warnings, &error));
    CHECK_TRUE(error.empty());
    CHECK_TRUE(warnings.empty());
    const TerrainDefinition* restored =
        roundTrip.document().terrainDefinition(7u);
    CHECK_NOT_NULL(restored);
    CHECK_TRUE(*restored == terrain);
    CHECK_INT_EQ(roundTrip.document().terrainAtLayer(0u, 0u, 0u), 7u);
    CHECK_INT_EQ(roundTrip.document().terrainAtLayer(0u, 1u, 0u), 7u);
    CHECK_INT_EQ(roundTrip.document().terrainAtLayer(1u, 1u, 1u), 7u);
    CHECK_TRUE(*roundTrip.document().tileStamp(3u) == stamp);
    CHECK_INT_EQ(roundTrip.document().tileAtLayer(0u, 0u, 0u),
        model.document().tileAtLayer(0u, 0u, 0u));

    // Bottom-left AY cell is index 2 in Tiled's top-first tile array.
    tiled["layers"][0]["data"][2] = 4u;
    writeFile(exportPath, tiled.dump());
    TilemapEditorModel edited;
    CHECK_TRUE(edited.importTiledMap(exportPath, &warnings, &error));
    CHECK_FALSE(warnings.empty());
    CHECK_INT_EQ(edited.document().tileAtLayer(0u, 0u, 0u), 4u);
    CHECK_INT_EQ(edited.document().terrainAtLayer(0u, 0u, 0u), 0u);
    CHECK_INT_EQ(edited.document().terrainAtLayer(0u, 1u, 0u), 7u);

    auto malformedLayer = tiled;
    malformedLayer["layers"][0]["properties"][0]["value"] = "[7]";
    writeFile(exportPath, malformedLayer.dump());
    const auto unchanged = edited.document().snapshot();
    CHECK_FALSE(edited.importTiledMap(exportPath, &warnings, &error));
    CHECK_FALSE(error.empty());
    CHECK_TRUE(edited.document().snapshot() == unchanged);

    // A malformed metadata version refuses the whole import transaction.
    const auto before = roundTrip.document().snapshot();
    for (auto& property : tiled["properties"]) {
        if (property.at("name") == "ayEditorMetadata") {
            auto metadata = nlohmann::json::parse(
                property.at("value").get<std::string>());
            metadata["version"] = 99;
            property["value"] = metadata.dump();
        }
    }
    writeFile(exportPath, tiled.dump());
    CHECK_FALSE(roundTrip.importTiledMap(exportPath, &warnings, &error));
    CHECK_FALSE(error.empty());
    CHECK_TRUE(roundTrip.document().snapshot() == before);
    std::remove(exportPath);
    std::remove(kMapPath);
}

TEST_CASE(ShadowStampUsesVersionThreeMetadataAndRejectsInvalidMask)
{
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(mapJson(R"("data":[1,2,3,4])"),
        model, error, warnings));
    TileStampDefinition stamp;
    stamp.stampId = 9u;
    stamp.name = "Shadow pair";
    stamp.cells = {{0, 0, 3u}, {1, 0, 0u}};
    stamp.cells[0].shadowMask = ShadowMask_TopLeft;
    stamp.cells[1].shadowMask = ShadowMask_None;
    CHECK_TRUE(model.document().setTileStamp(stamp));

    const char* path = "ay2d_tiled_shadow_stamp.tmj";
    CHECK_TRUE(model.exportTiledMap(path, &warnings, &error));
    CHECK_TRUE(error.empty());
    nlohmann::json tiled;
    { std::ifstream input(path); input >> tiled; }
    nlohmann::json metadata;
    for (const auto& property : tiled.at("properties")) {
        if (property.at("name") == "ayEditorMetadata") {
            metadata = nlohmann::json::parse(
                property.at("value").get<std::string>());
        }
    }
    CHECK_INT_EQ(metadata.at("version").get<uint32_t>(), 3u);
    const auto& cells = metadata.at("stamps").at(0).at("cells");
    CHECK_INT_EQ(cells.at(0).at("shadowMask").get<uint32_t>(),
        ShadowMask_TopLeft);
    CHECK_INT_EQ(cells.at(1).at("shadowMask").get<uint32_t>(),
        ShadowMask_None);

    TilemapEditorModel restored;
    CHECK_TRUE(restored.importTiledMap(path, &warnings, &error));
    CHECK_TRUE(*restored.document().tileStamp(9u) == stamp);
    const auto before = restored.document().snapshot();
    metadata["stamps"][0]["cells"][0]["shadowMask"] = 16u;
    for (auto& property : tiled["properties"]) {
        if (property.at("name") == "ayEditorMetadata") {
            property["value"] = metadata.dump();
        }
    }
    writeFile(path, tiled.dump());
    CHECK_FALSE(restored.importTiledMap(path, &warnings, &error));
    CHECK_TRUE(restored.document().snapshot() == before);
    metadata["stamps"][0]["cells"][0]["shadowMask"] = 1u;
    metadata["version"] = 2u;
    for (auto& property : tiled["properties"]) {
        if (property.at("name") == "ayEditorMetadata") {
            property["value"] = metadata.dump();
        }
    }
    writeFile(path, tiled.dump());
    CHECK_FALSE(restored.importTiledMap(path, &warnings, &error));
    CHECK_TRUE(restored.document().snapshot() == before);
    std::remove(path);
    std::remove(kMapPath);
}

TEST_CASE(SemanticStampUsesVersionTwoMetadataAndRejectsUnknownTerrain)
{
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(mapJson(R"("data":[1,2,3,4])"),
        model, error, warnings));
    TerrainDefinition terrain;
    terrain.terrainId = 7u;
    terrain.name = "Path";
    terrain.fallbackTileId = 1u;
    CHECK_TRUE(model.document().setTerrainDefinition(terrain));
    TileStampDefinition stamp;
    stamp.stampId = 3u;
    stamp.name = "Path end";
    stamp.cells = {{0, 0, 2u, 7u}, {1, 0, 3u}};
    CHECK_TRUE(model.document().setTileStamp(stamp));
    const char* path = "ay2d_tiled_semantic_stamp.tmj";
    CHECK_TRUE(model.exportTiledMap(path, &warnings, &error));
    nlohmann::json tiled;
    {
        std::ifstream input(path);
        input >> tiled;
    }
    nlohmann::json metadata;
    for (const auto& property : tiled.at("properties")) {
        if (property.at("name") == "ayEditorMetadata") {
            metadata = nlohmann::json::parse(
                property.at("value").get<std::string>());
        }
    }
    CHECK_INT_EQ(metadata.at("version").get<uint32_t>(), 2u);
    CHECK_INT_EQ(metadata.at("stamps")[0].at("cells")[0]
        .at("terrainId").get<uint32_t>(), 7u);
    TilemapEditorModel imported;
    CHECK_TRUE(imported.importTiledMap(path, &warnings, &error));
    CHECK_TRUE(*imported.document().tileStamp(3u) == stamp);

    const auto before = imported.document().snapshot();
    metadata["stamps"][0]["cells"][0]["terrainId"] = 99u;
    for (auto& property : tiled["properties"]) {
        if (property.at("name") == "ayEditorMetadata") {
            property["value"] = metadata.dump();
        }
    }
    writeFile(path, tiled.dump());
    CHECK_FALSE(imported.importTiledMap(path, &warnings, &error));
    CHECK_TRUE(imported.document().snapshot() == before);
    std::remove(path);
    std::remove(kMapPath);
}

TEST_CASE(AyEditorMetadataRequiresExportableTileReferences)
{
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(mapJson(R"("data":[1,2,3,4])"),
        model, error, warnings));
    TerrainDefinition terrain;
    terrain.terrainId = 9u;
    terrain.name = "Unmapped";
    terrain.fallbackTileId = 999u;
    CHECK_TRUE(model.document().setTerrainDefinition(terrain));
    const char* exportPath = "ay2d_tiled_unmapped_metadata.tmj";
    CHECK_FALSE(model.exportTiledMap(exportPath, &warnings, &error));
    CHECK_FALSE(error.empty());
    CHECK_FALSE(std::filesystem::exists(exportPath));
    std::remove(kMapPath);
}

TEST_CASE(NativeWangSetWarnsWithoutInventingAyTerrainRules)
{
    const std::string tileset = R"({"firstgid":1,"name":"Grid","image":"grid.png","imagewidth":32,"imageheight":32,"tilewidth":16,"tileheight":16,"tilecount":4,"columns":2,"wangsets":[{"name":"Edge","type":"edge","colors":[{"name":"Ground","color":"#ffffff","tile":0}],"wangtiles":[{"tileid":0,"wangid":[1,0,1,0,1,0,1,0]}]}]})";
    TilemapEditorModel model;
    std::string error;
    std::vector<std::string> warnings;
    CHECK_TRUE(importFrom(mapJson(R"("data":[1,2,3,4])", tileset),
        model, error, warnings));
    CHECK_TRUE(error.empty());
    CHECK_FALSE(warnings.empty());
    CHECK_TRUE(model.document().terrains().empty());
    checkFourCells(model);
    std::remove(kMapPath);
}

TEST_SUITE_END

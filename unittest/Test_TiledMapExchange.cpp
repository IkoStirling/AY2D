#include <AY2DEditor/TilemapEditorModel.h>
#include <AY2DEditor/TiledMapExchange.h>
#include <AYTest.h>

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

TEST_SUITE_END

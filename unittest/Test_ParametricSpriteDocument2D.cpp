#include <AY2DEditor/ParametricSpriteDocument2D.h>
#include <AYTest.h>
#include <nlohmann/json.hpp>
#include <cmath>
#include <string>
#include <vector>

using namespace ayt::ay2d;

namespace {
ParametricSpriteRig2D sampleRig() {
    ParametricSpriteRig2D rig;
    PuppetLayer2D layer;
    layer.name = "mouth";
    layer.texturePath = "avatar/mouth.png";
    layer.u0 = 0.25f;
    layer.u1 = 0.75f;
    layer.bindings.push_back({0, {}, {.scaleY = 0.7f}});
    CHECK(rig.load({{"mouthOpen", 0, 0, 1}}, {layer}));
    return rig;
}
}

TEST_SUITE(ParametricSpriteDocument2DTests)
TEST_CASE(roundtrip_keeps_authored_data_and_omits_live_pose) {
    auto source = sampleRig();
    CHECK(source.setParameters(
        std::vector<PuppetParameterValue2D>{{0, 0.8f}}));
    std::string json, error;
    CHECK(editor::saveParametricSpriteDocument2D(source, json, error));
    CHECK(json.find("AliyatPuppet2D") != std::string::npos);
    ParametricSpriteRig2D restored;
    CHECK(editor::loadParametricSpriteDocument2D(json, restored, error));
    CHECK_INT_EQ(restored.layerCount(), 1);
    CHECK(restored.layer(0).texturePath == "avatar/mouth.png");
    CHECK(std::abs(restored.layer(0).u0 - 0.25f) < 0.0001f);
    CHECK(std::abs(restored.parameterValue(0)) < 0.0001f);
    CHECK(restored.setParameters(
        std::vector<PuppetParameterValue2D>{{0, 1}}));
    std::vector<PuppetLayerPose2D> pose;
    CHECK(restored.evaluate(pose));
    CHECK(std::abs(pose[0].scaleY - 1.7f) < 0.0001f);
}
TEST_CASE(rejects_unknown_version_and_unsafe_texture_atomically) {
    auto rig = sampleRig();
    std::string json, error;
    CHECK(editor::saveParametricSpriteDocument2D(rig, json, error));
    auto invalid = json;
    const auto marker = invalid.find("avatar/mouth.png");
    CHECK(marker != std::string::npos);
    invalid.replace(marker, 16, "../private/x.png");
    CHECK_FALSE(editor::loadParametricSpriteDocument2D(invalid, rig, error));
    CHECK(rig.layer(0).texturePath == "avatar/mouth.png");
    invalid = json;
    const auto version = invalid.find("\"version\": 3");
    CHECK(version != std::string::npos);
    invalid.replace(version, 12, "\"version\": 4");
    CHECK_FALSE(editor::loadParametricSpriteDocument2D(invalid, rig, error));
    CHECK_INT_EQ(rig.parameterCount(), 1);
    invalid = json;
    const auto format = invalid.find("\"format\":");
    CHECK(format != std::string::npos);
    invalid.insert(format, "\"surprise\": true,\n  ");
    CHECK_FALSE(editor::loadParametricSpriteDocument2D(invalid, rig, error));
    CHECK(rig.layer(0).texturePath == "avatar/mouth.png");
}
TEST_CASE(version_three_parent_roundtrip_and_older_compatibility) {
    auto rig = sampleRig();
    PuppetLayer2D head;
    head.name = "head";
    head.texturePath = "avatar/head.png";
    PuppetLayer2D mouth = rig.layer(0);
    mouth.parentName = "head";
    CHECK(rig.load({{"mouthOpen", 0, 0, 1}}, {mouth, head}));
    CHECK_INT_EQ(rig.layerParentIndex(0), 1);
    CHECK_INT_EQ(rig.layerParentIndex(1), -1);
    std::string json, error;
    CHECK(editor::saveParametricSpriteDocument2D(rig, json, error));
    auto parsed = nlohmann::json::parse(json);
    CHECK_INT_EQ(parsed.at("version").get<int>(), 3);
    CHECK(parsed.at("layers")[0].at("parent") == "head");
    ParametricSpriteRig2D restored;
    CHECK(editor::loadParametricSpriteDocument2D(json, restored, error));
    CHECK_INT_EQ(restored.layerParentIndex(0), 1);
    parsed["version"] = 2;
    for (auto& layer : parsed["layers"]) layer.erase("variants");
    CHECK(editor::loadParametricSpriteDocument2D(parsed.dump(), restored, error));
    CHECK_INT_EQ(restored.layerParentIndex(0), 1);
    parsed["version"] = 1;
    for (auto& layer : parsed["layers"]) layer.erase("parent");
    CHECK(editor::loadParametricSpriteDocument2D(parsed.dump(), restored, error));
    CHECK_INT_EQ(restored.layerParentIndex(0), -1);
    parsed["layers"][0]["parent"] = "head";
    CHECK_FALSE(editor::loadParametricSpriteDocument2D(parsed.dump(), restored, error));
    CHECK_INT_EQ(restored.layerParentIndex(0), -1);
}
TEST_CASE(texture_variants_roundtrip_and_reject_unsafe_path) {
    auto rig = sampleRig();
    auto mouth = rig.layer(0);
    mouth.variants.push_back({0, 0.5f, "avatar/mouth-open.png",
                              0.1f, 0.2f, 0.8f, 0.9f});
    CHECK(rig.load({{"mouthOpen", 0, 0, 1}}, {mouth}));
    std::string json, error;
    CHECK(editor::saveParametricSpriteDocument2D(rig, json, error));
    ParametricSpriteRig2D restored;
    CHECK(editor::loadParametricSpriteDocument2D(json, restored, error));
    CHECK_INT_EQ(restored.layer(0).variants.size(), 1);
    CHECK(restored.setParameters(
        std::vector<PuppetParameterValue2D>{{0, 0.5f}}));
    std::vector<PuppetLayerPose2D> pose;
    CHECK(restored.evaluate(pose));
    CHECK_INT_EQ(pose[0].variantIndex, 0);
    auto invalid = nlohmann::json::parse(json);
    invalid["layers"][0]["variants"][0]["texture"] = "../private.png";
    CHECK_FALSE(editor::loadParametricSpriteDocument2D(
        invalid.dump(), restored, error));
    CHECK_INT_EQ(restored.layer(0).variants.size(), 1);
}
TEST_SUITE_END

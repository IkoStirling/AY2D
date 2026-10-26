#include <AY2D/TrackingParameterMap2D.h>
#include <AYTest.h>
#include <cmath>
#include <limits>

using namespace ayt::ay2d;

namespace {
ParametricSpriteRig2D rigWithMouth() {
    ParametricSpriteRig2D rig;
    PuppetLayer2D layer;
    layer.name = "face";
    layer.texturePath = "face.png";
    CHECK(rig.load({{"mouth", 0, 0, 1}}, {layer}));
    return rig;
}
}

TEST_SUITE(TrackingParameterMap2DTests)
TEST_CASE(capture_mapping_confidence_smoothing_and_timeout) {
    auto rig = rigWithMouth();
    TrackingParameterMap2D mapping;
    CHECK(mapping.configure(rig, {{"face.mouth", 0, 0, 100,
                                    0, 1, 0.6f, 0.1f}}, 200'000'000));
    CHECK(mapping.ingest({1'000'000'000, {{"face.mouth", 100, 1}}}, rig));
    CHECK(std::abs(rig.parameterValue(0) - 1) < 0.0001f);
    CHECK(mapping.ingest({1'100'000'000, {{"face.mouth", 0, 0.7f}}}, rig));
    CHECK(rig.parameterValue(0) < 0.37f && rig.parameterValue(0) > 0.36f);
    CHECK(mapping.ingest({1'150'000'000, {{"face.mouth", 100, 0.4f}}}, rig));
    CHECK(rig.parameterValue(0) < 0.37f && rig.parameterValue(0) > 0.36f);
    CHECK_FALSE(mapping.expire(1'299'000'000, rig));
    CHECK(mapping.expire(1'300'000'000, rig));
    CHECK(std::abs(rig.parameterValue(0)) < 0.0001f);
    CHECK_FALSE(mapping.expire(1'350'000'000, rig));
}
TEST_CASE(independent_channel_dropout_does_not_reset_live_tracking) {
    ParametricSpriteRig2D rig;
    PuppetLayer2D layer;
    layer.name = "face"; layer.texturePath = "face.png";
    CHECK(rig.load({{"mouth", 0, 0, 1}, {"brow", 0, 0, 1}}, {layer}));
    TrackingParameterMap2D mapping;
    CHECK(mapping.configure(rig, {
        {"face.mouth", 0, 0, 1, 0, 1, 0.5f, 0},
        {"face.brow", 1, 0, 1, 0, 1, 0.5f, 0}}, 200'000'000));
    CHECK(mapping.ingest({1'000'000'000, {{"face.mouth", 1, 1}}}, rig));
    CHECK(mapping.ingest({1'150'000'000, {{"face.brow", 0.8f, 1}}}, rig));
    CHECK(mapping.expire(1'200'000'000, rig));
    CHECK(std::abs(rig.parameterValue(0)) < 0.0001f);
    CHECK(std::abs(rig.parameterValue(1) - 0.8f) < 0.0001f);
    CHECK_FALSE(mapping.expire(1'250'000'000, rig));
    CHECK(mapping.ingest({1'300'000'000,
        {{"face.mouth", 0.6f, 1}, {"face.brow", 0.7f, 1}}}, rig));
    CHECK(std::abs(rig.parameterValue(0) - 0.6f) < 0.0001f);
    CHECK(mapping.expire(1'500'000'000, rig));
    CHECK(std::abs(rig.parameterValue(0)) < 0.0001f);
    CHECK(std::abs(rig.parameterValue(1)) < 0.0001f);
}
TEST_CASE(rejects_bad_frame_without_advancing_clock_or_pose) {
    auto rig = rigWithMouth();
    TrackingParameterMap2D mapping;
    CHECK(mapping.configure(rig, {{"hand.grip", 0, 0, 1,
                                    0, 1, 0.5f, 0}}, 1'000'000));
    CHECK(mapping.ingest({10, {{"hand.grip", 0.8f, 1}}}, rig));
    const auto before = rig.parameterValue(0);
    CHECK_FALSE(mapping.ingest({10, {{"hand.grip", 0, 1}}}, rig));
    CHECK_FALSE(mapping.ingest({11, {{"hand.grip", 0, 1},
                                    {"hand.grip", 1, 1}}}, rig));
    CHECK_FALSE(mapping.ingest({12, {{"hand.grip",
        std::numeric_limits<float>::quiet_NaN(), 1}}}, rig));
    CHECK_INT_EQ(mapping.lastTimestampNs(), 10);
    CHECK(std::abs(rig.parameterValue(0) - before) < 0.0001f);
    TrackingBinding2D bad{"hand.grip", 0, 1, 1, 0, 1, 0, 0};
    CHECK_FALSE(mapping.configure(rig, {bad}, 1'000'000));
    CHECK_INT_EQ(mapping.lastTimestampNs(), 10);
    auto other = rigWithMouth();
    PuppetLayer2D layer;
    layer.name = "face";
    layer.texturePath = "face.png";
    CHECK(other.load({{"different", 0, 0, 1}}, {layer}));
    CHECK_FALSE(mapping.ingest({13, {{"hand.grip", 1, 1}}}, other));
}
TEST_CASE(tracking_dropout_restores_current_expression_baseline) {
    ParametricSpriteRig2D rig;
    PuppetLayer2D layer;
    layer.name="face"; layer.texturePath="face.png";
    CHECK(rig.load({{"mouth",0,0,1}}, {layer},
                   {{"smile",{{0,0.8f}}}}));
    TrackingParameterMap2D mapping;
    CHECK(mapping.configure(rig,{{"face.mouth",0,0,1,0,1,0,0}},100));
    CHECK(rig.applyPreset("smile"));
    CHECK(std::abs(rig.parameterBaselineValue(0)-0.8f)<0.0001f);
    CHECK(mapping.ingest({1'000,{{"face.mouth",0.2f,1}}},rig));
    CHECK(std::abs(rig.parameterValue(0)-0.2f)<0.0001f);
    CHECK(mapping.expire(1'100,rig));
    CHECK(std::abs(rig.parameterValue(0)-0.8f)<0.0001f);
    CHECK(rig.blendPresets("","smile",0.5f));
    CHECK(std::abs(rig.parameterBaselineValue(0)-0.4f)<0.0001f);
    CHECK(mapping.ingest({1'200,{{"face.mouth",0.1f,1}}},rig));
    CHECK(mapping.expire(1'300,rig));
    CHECK(std::abs(rig.parameterValue(0)-0.4f)<0.0001f);
    rig.resetParameters();
    CHECK(std::abs(rig.parameterBaselineValue(0))<0.0001f);
    CHECK(std::abs(rig.parameterValue(0))<0.0001f);
}
TEST_CASE(extreme_finite_output_range_maps_without_intermediate_overflow) {
    ParametricSpriteRig2D rig;
    PuppetLayer2D layer;
    layer.name="face"; layer.texturePath="face.png";
    const auto limit=std::numeric_limits<float>::max();
    CHECK(rig.load({{"wide",-limit,0,limit}},{layer}));
    TrackingParameterMap2D mapping;
    CHECK(mapping.configure(rig,{{"wide",0,0,1,-limit,limit,0,0}},100));
    CHECK(mapping.ingest({1'000,{{"wide",0.75f,1}}},rig));
    CHECK(std::abs(double(rig.parameterValue(0))/double(limit)-0.5)<1e-6);
    CHECK(mapping.ingest({1'010,{{"wide",0,1}}},rig));
    CHECK(rig.parameterValue(0)==-limit);
}
TEST_SUITE_END

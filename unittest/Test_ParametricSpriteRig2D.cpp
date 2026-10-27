#include <AY2D/ParametricSpriteRig2D.h>
#include <AYTest.h>
#include <cmath>
#include <limits>
#include <vector>

using namespace ayt::ay2d;

namespace {
ParametricSpriteRig2D makeRig() {
    ParametricSpriteRig2D rig;
    PuppetLayer2D face;
    face.name = "face";
    face.texturePath = "face.png";
    face.renderLayer = 3;
    PuppetLayerBinding2D mouth;
    mouth.parameter = 0;
    mouth.atMinimum.scaleY = -0.2f;
    mouth.atMaximum.scaleY = 0.8f;
    mouth.atMaximum.opacity = -0.4f;
    face.bindings.push_back(mouth);
    PuppetLayer2D hand;
    hand.name = "hand";
    hand.texturePath = "hand.png";
    PuppetLayerBinding2D turn;
    turn.parameter = 1;
    turn.atMinimum.x = -4;
    turn.atMaximum.x = 4;
    hand.bindings.push_back(turn);
    CHECK(rig.load({{"mouth", 0, 0.5f, 1}, {"turn", -1, 0, 1}},
                   {face, hand}));
    return rig;
}
}

TEST_SUITE(ParametricSpriteRig2DTests)
TEST_CASE(positive_negative_and_batch_pose) {
    auto rig = makeRig();
    std::vector<PuppetLayerPose2D> poses;
    CHECK(rig.evaluate(poses));
    CHECK(poses.size() == 2);
    CHECK(std::abs(poses[0].scaleY - 1.0f) < 0.0001f);
    const PuppetParameterValue2D changes[]{{0, 1}, {1, -1}};
    CHECK(rig.setParameters(changes));
    CHECK(rig.evaluate(poses));
    CHECK(std::abs(poses[0].scaleY - 1.8f) < 0.0001f);
    CHECK(std::abs(poses[0].opacity - 0.6f) < 0.0001f);
    CHECK(std::abs(poses[1].x + 4.0f) < 0.0001f);
    CHECK(rig.setParameters(std::vector<PuppetParameterValue2D>{{0, -5}, {1, 5}}));
    CHECK(rig.evaluate(poses));
    CHECK(std::abs(poses[0].scaleY - 0.8f) < 0.0001f);
    CHECK(std::abs(poses[1].x - 4.0f) < 0.0001f);
    rig.resetParameters();
    CHECK(rig.evaluate(poses));
    CHECK(std::abs(poses[0].scaleY - 1.0f) < 0.0001f);
}
TEST_CASE(invalid_authoring_and_updates_are_atomic) {
    auto rig = makeRig();
    PuppetLayer2D bad;
    bad.name = "face";
    bad.texturePath = "bad.png";
    bad.bindings.push_back({9, {}, {}});
    CHECK_FALSE(rig.load({{"mouth", 0, 0, 1}}, {bad}));
    CHECK(rig.layerCount() == 2);
    const PuppetParameterValue2D badBatch[]{{0, 1},
        {1, std::numeric_limits<float>::quiet_NaN()}};
    CHECK_FALSE(rig.setParameters(badBatch));
    CHECK(std::abs(rig.parameterValue(0) - 0.5f) < 0.0001f);
    const PuppetParameterValue2D duplicate[]{{0, 0}, {0, 1}};
    CHECK_FALSE(rig.setParameters(duplicate));
    CHECK(std::abs(rig.parameterValue(0) - 0.5f) < 0.0001f);
    PuppetLayer2D collapse = rig.layer(0);
    collapse.bindings[0].atMaximum.scaleY = -2;
    CHECK_FALSE(rig.load({{"mouth", 0, 0.5f, 1}}, {collapse}));
    CHECK(rig.layerCount() == 2);
    CHECK(std::abs(rig.parameterValue(0) - 0.5f) < 0.0001f);
}
TEST_CASE(parent_graph_accepts_draw_order_independence_and_rejects_cycles) {
    ParametricSpriteRig2D rig;
    PuppetLayer2D hand, torso, head;
    hand.name = "hand"; hand.texturePath = "hand.png";
    hand.parentName = "torso";
    torso.name = "torso"; torso.texturePath = "torso.png";
    torso.parentName = "head";
    head.name = "head"; head.texturePath = "head.png";
    CHECK(rig.load({{"turn", -1, 0, 1}}, {hand, torso, head}));
    CHECK_INT_EQ(rig.layerParentIndex(0), 1);
    CHECK_INT_EQ(rig.layerParentIndex(1), 2);
    CHECK_INT_EQ(rig.layerParentIndex(2), -1);
    head.parentName = "hand";
    CHECK_FALSE(rig.load({{"turn", -1, 0, 1}}, {hand, torso, head}));
    CHECK_INT_EQ(rig.layerParentIndex(2), -1);
    hand.parentName = "missing";
    head.parentName.clear();
    CHECK_FALSE(rig.load({{"turn", -1, 0, 1}}, {hand, torso, head}));
    CHECK_INT_EQ(rig.layerParentIndex(0), 1);
}
TEST_CASE(texture_variant_threshold_and_priority_are_stable) {
    ParametricSpriteRig2D rig;
    PuppetLayer2D face;
    face.name = "face"; face.texturePath = "neutral.png";
    face.variants.push_back({0, 0.3f, "smile.png"});
    face.variants.push_back({1, 0.8f, "blink.png"});
    CHECK(rig.load({{"smile", 0, 0, 1}, {"blink", 0, 0, 1}}, {face}));
    std::vector<PuppetLayerPose2D> pose;
    CHECK(rig.evaluate(pose));
    CHECK_INT_EQ(pose[0].variantIndex, -1);
    CHECK(rig.setParameters(std::vector<PuppetParameterValue2D>{{0, 0.3f}}));
    CHECK(rig.evaluate(pose));
    CHECK_INT_EQ(pose[0].variantIndex, 0);
    CHECK(rig.setParameters(std::vector<PuppetParameterValue2D>{{1, 0.8f}}));
    CHECK(rig.evaluate(pose));
    CHECK_INT_EQ(pose[0].variantIndex, 1);
    face.variants[1].threshold = 2;
    CHECK_FALSE(rig.load({{"smile", 0, 0, 1}, {"blink", 0, 0, 1}}, {face}));
    CHECK_INT_EQ(rig.layer(0).variants.size(), 2);
}
TEST_CASE(preset_load_rejects_duplicate_or_out_of_range_without_replacing_rig) {
    auto rig = makeRig();
    auto face = rig.layer(0);
    CHECK_FALSE(rig.load({{"mouth", 0, 0.5f, 1}}, {face},
        {{"smile", {{0, 0.8f}, {0, 0.9f}}}}));
    CHECK_INT_EQ(rig.parameterCount(), 2);
    CHECK_FALSE(rig.load({{"mouth", 0, 0.5f, 1}}, {face},
        {{"smile", {{0, 2.0f}}}}));
    CHECK_INT_EQ(rig.presetCount(), 0);
    CHECK_FALSE(rig.applyPreset("smile"));
}
TEST_CASE(preset_blend_uses_complete_poses_and_rejects_invalid_weight) {
    auto rig = makeRig();
    CHECK(rig.load({{"mouth", 0, 0.5f, 1}, {"turn", -1, 0, 1}},
                   {rig.layer(0), rig.layer(1)},
                   {{"smile", {{0, 1}}}, {"look", {{1, -1}}}}));
    CHECK(rig.blendPresets("smile", "look", 0.25f));
    CHECK(std::abs(rig.parameterValue(0) - 0.875f) < 0.0001f);
    CHECK(std::abs(rig.parameterValue(1) + 0.25f) < 0.0001f);
    CHECK(rig.blendPresets("", "smile", 0.5f));
    CHECK(std::abs(rig.parameterValue(0) - 0.75f) < 0.0001f);
    CHECK(std::abs(rig.parameterValue(1)) < 0.0001f);
    CHECK_FALSE(rig.blendPresets("missing", "look", 0.5f));
    CHECK_FALSE(rig.blendPresets("smile", "look",
        std::numeric_limits<float>::quiet_NaN()));
    CHECK_FALSE(rig.blendPresets("smile", "look", 1.1f));
    CHECK(std::abs(rig.parameterValue(0) - 0.75f) < 0.0001f);
    CHECK(rig.blendPresets("look", "", 1.0f));
    CHECK(std::abs(rig.parameterValue(1)) < 0.0001f);
}
TEST_CASE(extreme_finite_parameter_range_keeps_correct_endpoint_pose) {
    ParametricSpriteRig2D rig;
    PuppetLayer2D layer;
    layer.name = "face";
    layer.texturePath = "face.png";
    PuppetLayerBinding2D binding;
    binding.parameter = 0;
    binding.atMinimum.x = -8.0f;
    binding.atMaximum.x = 8.0f;
    layer.bindings.push_back(binding);
    const auto limit = std::numeric_limits<float>::max();
    CHECK(rig.load({{"wide", -limit, limit * 0.5f, limit}}, {layer}));
    std::vector<PuppetLayerPose2D> pose;
    CHECK(rig.setParameters(std::vector<PuppetParameterValue2D>{{0, -limit}}));
    CHECK(rig.evaluate(pose));
    CHECK(std::abs(pose[0].x + 8.0f) < 0.0001f);
    CHECK(rig.setParameters(std::vector<PuppetParameterValue2D>{{0, limit}}));
    CHECK(rig.evaluate(pose));
    CHECK(std::abs(pose[0].x - 8.0f) < 0.0001f);
}
TEST_CASE(mesh_vertices_follow_parameters_and_selected_texture_rect) {
    ParametricSpriteRig2D rig;
    PuppetLayer2D layer;
    layer.name="face"; layer.texturePath="face.png";
    layer.u0=.25f; layer.u1=.75f;
    layer.variants.push_back({0,.5f,"smile.png",.1f,.2f,.9f,.8f});
    PuppetLayerMesh2D mesh;
    mesh.vertices={{-1,-1,0,0},{1,-1,1,0},{0,1,.5f,1}};
    mesh.indices={0,1,2};
    PuppetMeshBinding2D deform;
    deform.parameter=0;
    deform.atMinimum={{0,0},{0,0},{-.5f,0}};
    deform.atMaximum={{0,0},{0,0},{.5f,0}};
    mesh.bindings.push_back(deform);
    layer.mesh=mesh;
    CHECK(rig.load({{"smile",-1,0,1}},{layer}));
    std::vector<PuppetMeshVertex2D> vertices;
    CHECK(rig.evaluateMesh(0,vertices));
    CHECK(vertices.size()==3);
    CHECK(std::abs(vertices[2].x)<.0001f);
    CHECK(std::abs(vertices[2].u-.5f)<.0001f);
    CHECK(rig.setParameters(std::vector<PuppetParameterValue2D>{{0,1}}));
    CHECK(rig.evaluateMesh(0,vertices));
    CHECK(std::abs(vertices[2].x-.5f)<.0001f);
    CHECK(std::abs(vertices[0].u-.1f)<.0001f &&
          std::abs(vertices[2].v-.8f)<.0001f);
    CHECK_FALSE(rig.evaluateMesh(1,vertices));
    CHECK(vertices.size()==3 && std::abs(vertices[2].x-.5f)<.0001f);

    layer.mesh->indices={0,1,1};
    CHECK_FALSE(rig.load({{"smile",-1,0,1}},{layer}));
    CHECK(rig.layer(0).mesh->indices[2]==2);
    layer.mesh=mesh;
    layer.mesh->bindings[0].atMaximum.pop_back();
    CHECK_FALSE(rig.load({{"smile",-1,0,1}},{layer}));
    CHECK(rig.layer(0).mesh->vertices.size()==3);
}
TEST_SUITE_END

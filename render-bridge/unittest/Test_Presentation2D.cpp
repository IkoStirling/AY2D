#include <AY2DRenderBridge/Presentation2D.h>
#include <AYTest.h>

#include <array>

using namespace ayt::ay2d;
using namespace ayt::ay2d::renderbridge;

TEST_SUITE(Presentation2DBridge)

TEST_CASE(masked_puppet_material_requires_both_textures_and_draws_mesh) {
    ayt::render::Renderer renderer;
    ayt::render::InitDesc desc;
    desc.backend=ayt::render::Backend::Noop;
    CHECK(renderer.initialize(desc));
    const std::uint8_t white[4]={255,255,255,255};
    auto albedo=renderer.createTextureFromRgba8(1,1,white);
    auto mask=renderer.createTextureFromRgba8(1,1,white);
    CHECK(albedo.isValid() && mask.isValid());
    CHECK_FALSE(createPuppetMaskedMaterial2D(renderer,{},mask).isValid());
    CHECK_FALSE(createPuppetMaskedMaterial2D(renderer,albedo,{}).isValid());
    auto material=createPuppetMaskedMaterial2D(renderer,albedo,mask);
    CHECK(material.isValid());
    if (material.isValid()) {
        auto quad=renderer.createUnitQuad();
        CHECK(quad.isValid());
        ayt::render::DrawPayload2D payload;
        ayt::render::DrawItem item;
        item.mesh=quad;
        item.material=material;
        item.payload=&payload;
        ayt::render::RenderScene scene;
        scene.add(item);
        renderer.beginFrame({});
        renderer.render(scene);
        renderer.endFrame();
        CHECK(renderer.getFrameStats().drawCalls==1);
        renderer.destroyMesh(quad);
        renderer.destroyMaterial(material);
    }
    renderer.destroyTexture(mask);
    renderer.destroyTexture(albedo);
    renderer.shutdown();
}

TEST_CASE(puppet_mesh_updates_in_place_and_replaces_changed_topology) {
    ayt::render::Renderer renderer;
    ayt::render::InitDesc desc;
    desc.backend=ayt::render::Backend::Noop;
    CHECK(renderer.initialize(desc));
    ParametricSpriteRig2D rig;
    PuppetLayer2D layer;
    layer.name="face";
    layer.texturePath="face.png";
    layer.renderLayer=3;
    layer.variants.push_back({0,.5f,"smile.png",0,0,1,1});
    PuppetLayerMesh2D mesh;
    mesh.vertices={{-1,-1,0,0},{1,-1,1,0},{0,1,.5f,1}};
    mesh.indices={0,1,2};
    PuppetMeshBinding2D binding;
    binding.parameter=0;
    binding.atMinimum={{0,0},{0,0},{-.25f,0}};
    binding.atMaximum={{0,0},{0,0},{.25f,0}};
    mesh.bindings.push_back(binding);
    layer.mesh=mesh;
    CHECK(rig.load({{"expression",-1,0,1}},{layer}));
    PuppetMeshGpuLayer2D state;
    CHECK(syncPuppetMeshGpuLayer2D(renderer,rig,0,state));
    CHECK(state.mesh.isValid() && state.indices==mesh.indices);
    const auto firstId=state.mesh.id;
    CHECK_FALSE(syncPuppetMeshGpuLayer2D(renderer,rig,1,state));
    CHECK(state.mesh.id==firstId);
    CHECK(rig.setParameters(std::array{PuppetParameterValue2D{0,1}}));
    CHECK(syncPuppetMeshGpuLayer2D(renderer,rig,0,state));
    CHECK(state.mesh.id==firstId);
    std::vector<PuppetLayerPose2D> poses;
    CHECK(rig.evaluate(poses));
    CHECK(activePuppetMeshTexture2D(rig,0,poses[0]) &&
          *activePuppetMeshTexture2D(rig,0,poses[0])=="smile.png");
    ayt::render::DrawPayload2D payload;
    ayt::render::DrawItem item;
    ayt::render::MaterialHandle material{1};
    CHECK(makePuppetMeshDraw2D(rig,0,poses[0],state,material,
        ayt::math::Float4x4::identity(),9,payload,item));
    CHECK(item.mesh.id==firstId && item.payload==&payload);
    CHECK(payload.uvMapping==ayt::render::UvMapping2D::BakedAtlas);
    CHECK(payload.packedSortKey==(3u<<24 | 9u));
    CHECK_FALSE(makePuppetMeshDraw2D(rig,0,poses[0],state,{},
        ayt::math::Float4x4::identity(),99,payload,item));
    CHECK(item.mesh.id==firstId && payload.packedSortKey==(3u<<24 | 9u));

    layer.mesh->vertices.push_back({-1,1,0,1});
    layer.mesh->indices={0,1,2,0,2,3};
    layer.mesh->bindings[0].atMinimum.push_back({0,0});
    layer.mesh->bindings[0].atMaximum.push_back({0,0});
    CHECK(rig.load({{"expression",-1,0,1}},{layer}));
    CHECK(syncPuppetMeshGpuLayer2D(renderer,rig,0,state));
    CHECK(state.mesh.id!=firstId && state.indices.size()==6);
    releasePuppetMeshGpuLayer2D(renderer,state);
    CHECK_FALSE(state.mesh.isValid());
    renderer.shutdown();
}

TEST_CASE(mixture_chunk_upload_reuses_texture_and_preserves_invalid_input) {
    ayt::render::Renderer renderer;
    ayt::render::InitDesc desc;
    desc.backend=ayt::render::Backend::Noop;
    CHECK(renderer.initialize(desc));
    MixtureChunkImage2D image;
    image.chunk={0,0};
    image.validCols=32;
    image.validRows=32;
    image.rgba[0]=255;
    image.rgba[3]=255;
    ayt::render::TextureHandle texture;
    CHECK(uploadMixtureChunkImage2D(renderer,image,texture));
    CHECK(texture.isValid());
    const auto firstId=texture.id;
    image.rgba[1]=120;
    CHECK(uploadMixtureChunkImage2D(renderer,image,texture));
    CHECK(texture.id==firstId);
    image.validRows=0;
    CHECK_FALSE(uploadMixtureChunkImage2D(renderer,image,texture));
    CHECK(texture.id==firstId);
    renderer.destroyTexture(texture);
    image.validRows=32;
    texture=renderer.createTextureFromRgba8(32,32,image.rgba.data(),
        "mixture_bridge_static");
    CHECK(texture.isValid());
    const auto staticId=texture.id;
    CHECK(uploadMixtureChunkImage2D(renderer,image,texture));
    CHECK(texture.isValid() && texture.id!=staticId);
    renderer.destroyTexture(texture);
    renderer.shutdown();
}

TEST_SUITE_END

int main() { return ayt::test::runAllTests("AY2D_RenderBridgeTests"); }

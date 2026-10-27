#include <AY2DRenderBridge/PuppetTextureResidency2D.h>
#include <AY2DEditor/ParametricSpriteDocument2D.h>
#include <AYResource/assetsImpl/Texture.h>
#include <AYTest.h>

#include <memory>
#include <utility>

using namespace ayt::ay2d;
using namespace ayt::ay2d::renderbridge;

namespace {
ParametricSpriteResource2D puppet() {
    ParametricSpriteRig2D rig;
    PuppetLayer2D layer;
    layer.name = "face";
    layer.texturePath = "avatar/base.png";
    layer.maskTexturePath = "avatar/mask.png";
    if (!rig.load({{"expression", 0, 0, 1}}, {layer})) return {};
    std::string bytes, error;
    if (!editor::saveParametricSpriteDocument2D(rig, bytes, error)) return {};
    ParametricSpriteResource2D document;
    if (!document.loadFromBytes(bytes, "avatar/face.pup")) return {};
    return document;
}

std::vector<ParametricSpriteTextureLease2D> cpuTextures() {
    auto base = std::make_shared<ayt::resource::Texture>();
    auto mask = std::make_shared<ayt::resource::Texture>();
    base->createSolidColor(2, 2, 255, 0, 0);
    mask->createSolidColor(2, 2, 255, 255, 255, 128);
    return {{"avatar/base.png", base}, {"avatar/mask.png", mask}};
}
} // namespace

TEST_SUITE(PuppetTextureResidency2DTests)

TEST_CASE(complete_gpu_set_can_replace_old_without_reusing_handles) {
    ayt::render::Renderer renderer;
    ayt::render::InitDesc desc;
    desc.backend = ayt::render::Backend::Noop;
    CHECK(renderer.initialize(desc));
    auto document = puppet();
    auto cpu = cpuTextures();
    CHECK(document.isLoaded());
    PuppetGpuTextureSet2D current;
    std::string error;
    CHECK(createPuppetGpuTextureSet2D(renderer, document, cpu, current, error));
    CHECK(error.empty());
    CHECK(current.textures.size() == 2);
    const auto oldBase = findPuppetGpuTexture2D(current, "avatar/base.png");
    const auto oldMask = findPuppetGpuTexture2D(current, "avatar/mask.png");
    CHECK(oldBase.isValid() && oldMask.isValid());
    CHECK_FALSE(findPuppetGpuTexture2D(current, "avatar/missing.png").isValid());

    CHECK_FALSE(createPuppetGpuTextureSet2D(renderer, document, cpu, current, error));
    CHECK(findPuppetGpuTexture2D(current, "avatar/base.png").id == oldBase.id);
    PuppetGpuTextureSet2D staged;
    std::swap(cpu[0], cpu[1]);
    CHECK_FALSE(createPuppetGpuTextureSet2D(renderer, document, cpu, staged, error));
    CHECK(staged.textures.empty());
    std::swap(cpu[0], cpu[1]);
    auto* mask = static_cast<ayt::resource::Texture*>(cpu[1].texture.get());
    mask->_format = ayt::resource::TextureFormat::RGB8;
    CHECK_FALSE(createPuppetGpuTextureSet2D(renderer, document, cpu, staged, error));
    CHECK(staged.textures.empty());
    mask->_format = ayt::resource::TextureFormat::RGBA8;
    CHECK(createPuppetGpuTextureSet2D(renderer, document, cpu, staged, error));
    CHECK(findPuppetGpuTexture2D(staged, "avatar/base.png").id != oldBase.id);
    CHECK(findPuppetGpuTexture2D(staged, "avatar/mask.png").id != oldMask.id);
    current.swap(staged);
    CHECK(findPuppetGpuTexture2D(current, "avatar/base.png").isValid());
    releasePuppetGpuTextureSet2D(renderer, staged);
    CHECK(staged.textures.empty());
    releasePuppetGpuTextureSet2D(renderer, current);
    releasePuppetGpuTextureSet2D(renderer, current);
    CHECK(current.textures.empty());
    renderer.shutdown();
}

TEST_SUITE_END

int main() { return ayt::test::runAllTests("AY2D_PuppetGpuTests"); }

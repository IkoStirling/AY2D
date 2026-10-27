#include <AY2DRenderBridge/SpriteClipTextureResidency2D.h>
#include <AY2DRenderBridge/SpriteClipAlphaQuery2D.h>
#include <AY2DEditor/SpriteClipDocument2D.h>
#include <AYResource/assetsImpl/Texture.h>
#include <AYTest.h>

#include <memory>
#include <utility>

using namespace ayt::ay2d;
using namespace ayt::ay2d::renderbridge;

namespace {
SpriteClipResource2D document() {
    SpriteClipSet2D set;
    set.pages = {{"actor/b.png", 2, 2}, {"actor/a.png", 2, 2}};
    SpriteClipFrame2D frame;
    frame.page = 1;
    frame.width = frame.height = 2;
    frame.canvasWidth = frame.canvasHeight = 2;
    frame.pivotX = 1;
    frame.pivotY = 1;
    set.clips.push_back({"idle", true, {frame}});
    std::string bytes;
    if (!editor::encodeSpriteClipDocument2D(set, bytes)) return {};
    SpriteClipResource2D result;
    if (!result.loadFromBytes(bytes, "actor/actor.spc")) return {};
    return result;
}

std::vector<SpriteClipPageLease2D> cpuPages() {
    auto a = std::make_shared<ayt::resource::Texture>();
    auto b = std::make_shared<ayt::resource::Texture>();
    a->createSolidColor(2, 2, 255, 0, 0);
    b->createSolidColor(2, 2, 0, 255, 0);
    return {{"actor/a.png", a}, {"actor/b.png", b}};
}
} // namespace

TEST_SUITE(SpriteClipTextureResidency2DTests)

TEST_CASE(complete_atlas_can_be_staged_replaced_and_released) {
    ayt::render::Renderer renderer;
    ayt::render::InitDesc desc;
    desc.backend = ayt::render::Backend::Noop;
    CHECK(renderer.initialize(desc));
    auto clipDocument = document();
    auto cpu = cpuPages();
    CHECK(clipDocument.isLoaded());
    std::string error;
    std::uint64_t bytes = 999;
    CHECK(measureSpriteClipGpuPages2D(clipDocument, cpu, bytes, error));
    CHECK(bytes == 32);
    SpriteClipGpuPageSet2D current;
    CHECK_FALSE(createSpriteClipGpuPageSet2D(
        renderer, clipDocument, cpu, current, error, 31));
    CHECK(current.pages.empty());
    CHECK(current.rgba8Bytes == 0);
    CHECK(createSpriteClipGpuPageSet2D(renderer, clipDocument, cpu, current, error));
    CHECK(error.empty());
    CHECK(current.pages.size() == 2);
    CHECK(current.rgba8Bytes == 32);
    const auto old = findSpriteClipGpuPage2D(current, "actor/a.png");
    CHECK(old.isValid());
    CHECK_FALSE(findSpriteClipGpuPage2D(current, "actor/missing.png").isValid());
    CHECK_FALSE(createSpriteClipGpuPageSet2D(renderer, clipDocument, cpu, current, error));
    CHECK(findSpriteClipGpuPage2D(current, "actor/a.png").id == old.id);

    SpriteClipGpuPageSet2D staged;
    std::swap(cpu[0], cpu[1]);
    CHECK_FALSE(createSpriteClipGpuPageSet2D(renderer, clipDocument, cpu, staged, error));
    CHECK(staged.pages.empty());
    CHECK(staged.rgba8Bytes == 0);
    CHECK_FALSE(measureSpriteClipGpuPages2D(clipDocument, cpu, bytes, error));
    CHECK(bytes == 32);
    std::swap(cpu[0], cpu[1]);
    auto* image = static_cast<ayt::resource::Texture*>(cpu[0].texture.get());
    image->_format = ayt::resource::TextureFormat::RGB8;
    CHECK_FALSE(createSpriteClipGpuPageSet2D(renderer, clipDocument, cpu, staged, error));
    CHECK(staged.pages.empty());
    image->_format = ayt::resource::TextureFormat::RGBA8;
    image->_width = 3;
    CHECK_FALSE(createSpriteClipGpuPageSet2D(renderer, clipDocument, cpu, staged, error));
    CHECK(staged.pages.empty());
    image->_width = 2;
    CHECK(createSpriteClipGpuPageSet2D(renderer, clipDocument, cpu, staged, error));
    CHECK(staged.rgba8Bytes == 32);
    CHECK(findSpriteClipGpuPage2D(staged, "actor/a.png").id != old.id);
    current.swap(staged);
    CHECK(current.rgba8Bytes == 32);
    CHECK(staged.rgba8Bytes == 32);
    CHECK(findSpriteClipGpuPage2D(current, "actor/a.png").isValid());
    releaseSpriteClipGpuPageSet2D(renderer, staged);
    releaseSpriteClipGpuPageSet2D(renderer, current);
    releaseSpriteClipGpuPageSet2D(renderer, current);
    CHECK(current.pages.empty());
    CHECK(current.rgba8Bytes == 0);
    renderer.shutdown();
}

TEST_CASE(alpha_pick_uses_canvas_pivot_mirror_and_rotation) {
    const auto clipDocument = document();
    auto cpu = cpuPages();
    auto* image = static_cast<ayt::resource::Texture*>(cpu[0].texture.get());
    const std::uint8_t rgba[] = {
        255, 0, 0, 255, 255, 0, 0, 80,
        0, 0, 0, 0, 255, 0, 0, 255};
    image->setImageData(rgba, sizeof(rgba));
    const auto& set = clipDocument.clips();
    const auto& frame = set.clips[0].frames[0];
    SpriteClipAlphaPlacement2D placement;
    placement.anchorX = 10.0;
    placement.anchorY = 20.0;
    SpriteClipAlphaSample2D result;
    CHECK(sampleSpriteClipAlpha2D(set, frame, cpu, placement,
                                  9.5, 20.5, 128, result));
    CHECK(result.insideFrame);
    CHECK(result.hit);
    CHECK(result.alpha == 255);
    CHECK(result.canvasX == 0);
    CHECK(result.canvasY == 0);
    CHECK(sampleSpriteClipAlpha2D(set, frame, cpu, placement,
                                  10.5, 20.5, 128, result));
    CHECK(result.insideFrame);
    CHECK_FALSE(result.hit);
    CHECK(result.alpha == 80);
    CHECK(result.canvasX == 1);
    CHECK(sampleSpriteClipAlpha2D(set, frame, cpu, placement,
                                  12.0, 20.0, 1, result));
    CHECK_FALSE(result.insideFrame);
    CHECK_FALSE(result.hit);
    placement.mirrorX = true;
    CHECK(sampleSpriteClipAlpha2D(set, frame, cpu, placement,
                                  10.5, 20.5, 128, result));
    CHECK(result.hit);
    CHECK(result.canvasX == 0);
    placement.mirrorX = false;
    placement.rotationRadians = 1.5707963267948966;
    CHECK(sampleSpriteClipAlpha2D(set, frame, cpu, placement,
                                  9.5, 19.5, 128, result));
    CHECK(result.hit);
    CHECK(result.canvasY == 0);
    auto trimmed = set;
    auto& trimmedFrame = trimmed.clips[0].frames[0];
    trimmedFrame.canvasWidth = trimmedFrame.canvasHeight = 4;
    trimmedFrame.trimX = trimmedFrame.trimY = 1;
    trimmedFrame.pivotX = trimmedFrame.pivotY = 2;
    placement.rotationRadians = 0.0;
    CHECK(sampleSpriteClipAlpha2D(trimmed, trimmedFrame, cpu, placement,
                                  9.5, 20.5, 128, result));
    CHECK(result.hit);
    CHECK(result.canvasX == 1);
    CHECK(result.canvasY == 1);
    CHECK_FALSE(sampleSpriteClipAlpha2D(set, frame, cpu, placement,
                                        9.5, 19.5, 0, result));
    CHECK(result.hit);
    cpu[0].logicalPath = "other/page.png";
    CHECK_FALSE(sampleSpriteClipAlpha2D(set, frame, cpu, placement,
                                        9.5, 19.5, 128, result));
    CHECK(result.hit);
}

TEST_SUITE_END

int main() { return ayt::test::runAllTests("AY2D_SpriteClipGpuTests"); }

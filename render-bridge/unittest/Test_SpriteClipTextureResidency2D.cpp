#include <AY2DRenderBridge/SpriteClipTextureResidency2D.h>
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

TEST_SUITE_END

int main() { return ayt::test::runAllTests("AY2D_SpriteClipGpuTests"); }

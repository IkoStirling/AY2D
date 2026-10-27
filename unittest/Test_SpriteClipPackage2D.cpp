#include <AY2DEditor/SpriteClipPackage2D.h>
#include <AY2DEditor/SpriteClipDocument2D.h>
#include <AY2DEditor/SpriteClipRouteDocument2D.h>
#include <AYTest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace {
static constexpr unsigned char kPng[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D,
    0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x04,
    0x08, 0x06, 0x00, 0x00, 0x00, 0xA9, 0xF1, 0x9E, 0x7E, 0x00, 0x00, 0x00,
    0x4F, 0x49, 0x44, 0x41, 0x54, 0x78, 0x01, 0x01, 0x44, 0x00, 0xBB, 0xFF,
    0x00, 0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00,
    0xFF, 0xFF, 0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00,
    0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0x00, 0xFF,
    0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0xFF,
    0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF,
    0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0xFF, 0x3C, 0x40, 0x1F, 0xE1,
    0x52, 0xED, 0xFF, 0xA2, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44,
    0xAE, 0x42, 0x60, 0x82,
};

void write(const fs::path& path, const std::string& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

std::string document() {
    ayt::ay2d::SpriteClipSet2D set;
    set.pages.push_back({"textures/actor.png", 4, 4});
    ayt::ay2d::SpriteClipFrame2D frame;
    frame.width = frame.height = 4;
    frame.canvasWidth = frame.canvasHeight = 4;
    frame.pivotX = 2; frame.pivotY = 3;
    set.clips.push_back({"idle", true, {frame}});
    std::string result;
    if (!ayt::ay2d::editor::encodeSpriteClipDocument2D(set, result)) return {};
    return result;
}
} // namespace

TEST_SUITE(SpriteClipPackage2DTests)

TEST_CASE(complete_png_closure_is_required_and_failures_preserve_report) {
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = fs::temp_directory_path() /
        ("ay-sprite-package-" + std::to_string(nonce));
    fs::create_directory(root);
    struct Cleanup {
        fs::path root;
        ~Cleanup() { std::error_code ignored; fs::remove_all(root, ignored); }
    } cleanup{root};
    write(root / "actors/hero.spc", document());
    write(root / "textures/actor.png", std::string(
        reinterpret_cast<const char*>(kPng), sizeof(kPng)));
    ayt::ay2d::editor::SpriteClipPackageReport2D report;
    std::string error;
    CHECK(ayt::ay2d::editor::inspectSpriteClipPackage2D(
        root, "actors/hero.spc", report, error));
    CHECK(report.outputPaths.size() == 2);
    CHECK(report.outputPaths[0] == "actors/hero.spc");
    CHECK(report.outputPaths[1] == "textures/actor.png");
    CHECK(report.decodedRgbaBytes == 64);
    CHECK(error.empty());
    write(root / "textures/actor.png", "broken image");
    CHECK_FALSE(ayt::ay2d::editor::inspectSpriteClipPackage2D(
        root, "actors/hero.spc", report, error));
    CHECK(report.outputPaths.size() == 2);
    CHECK(report.decodedRgbaBytes == 64);
}

TEST_CASE(bound_route_package_checks_clip_and_page_closure) {
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = fs::temp_directory_path() /
        ("ay-sprite-routes-" + std::to_string(nonce));
    fs::create_directory(root);
    struct Cleanup {
        fs::path root;
        ~Cleanup() { std::error_code ignored; fs::remove_all(root, ignored); }
    } cleanup{root};
    write(root / "actors/hero.spc", document());
    write(root / "textures/actor.png", std::string(
        reinterpret_cast<const char*>(kPng), sizeof(kPng)));
    ayt::ay2d::SpriteClipSet2D set;
    CHECK(ayt::ay2d::editor::decodeSpriteClipDocument2D(document(), set));
    std::string routes;
    CHECK(ayt::ay2d::editor::encodeBoundSpriteClipRouteDocument2D(
        {{"idle", ayt::ay2d::SpriteFacing2D::Any, "idle", false}},
        set, "actors/hero.spc", routes));
    write(root / "actors/hero.sproutes", routes);
    ayt::ay2d::editor::SpriteClipPackageReport2D report;
    std::string error;
    CHECK(ayt::ay2d::editor::inspectSpriteClipRoutePackage2D(
        root, "actors/hero.sproutes", report, error));
    CHECK(report.outputPaths == std::vector<std::string>({
        "actors/hero.spc", "actors/hero.sproutes", "textures/actor.png"}));
    CHECK(report.decodedRgbaBytes == 64);
    const auto clipField = routes.find("\"clip\": \"idle\"");
    CHECK(clipField != std::string::npos);
    if (clipField == std::string::npos) return;
    routes.replace(clipField, std::string("\"clip\": \"idle\"").size(),
                   "\"clip\": \"gone\"");
    write(root / "actors/hero.sproutes", routes);
    CHECK_FALSE(ayt::ay2d::editor::inspectSpriteClipRoutePackage2D(
        root, "actors/hero.sproutes", report, error));
    CHECK(report.outputPaths.size() == 3);
}

TEST_SUITE_END

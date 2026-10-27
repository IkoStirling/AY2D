#include <AY2DEditor/ParametricSpritePackage2D.h>
#include <AY2DEditor/ParametricSpriteDocument2D.h>
#include <AYTest.h>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace ayt::ay2d;
namespace {
namespace fs=std::filesystem;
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
std::string png() {
    return {reinterpret_cast<const char*>(kPng),sizeof(kPng)};
}
struct TempTree {
    fs::path root;
    TempTree() {
        const auto nonce=std::chrono::steady_clock::now().time_since_epoch().count();
        root=fs::temp_directory_path()/
            ("aliyat-puppet-package-"+std::to_string(nonce));
        fs::create_directory(root);
    }
    ~TempTree() { std::error_code ec; fs::remove_all(root,ec); }
};
void write(const fs::path& path,const std::string& contents) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path,std::ios::binary);
    file<<contents;
}
std::string read(const fs::path& path) {
    std::ifstream file(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
}
std::string document() {
    ParametricSpriteRig2D rig;
    PuppetLayer2D face;
    face.name="face"; face.texturePath="textures/base.png";
    face.maskTexturePath="textures/mask.png";
    face.variants.push_back({0,0.5f,"textures/blink.png"});
    PuppetLayerMesh2D mesh;
    mesh.vertices={{-1,-1,0,0},{1,-1,1,0},{0,1,.5f,1}};
    mesh.indices={0,1,2};
    face.mesh=std::move(mesh);
    PuppetLayer2D hair;
    hair.name="hair"; hair.texturePath="textures/base.png";
    CHECK(rig.load({{"blink",0,0,1}},{face,hair},
                   {{"blink",{{0,1}}}}));
    std::string json,error;
    CHECK(editor::saveParametricSpriteDocument2D(rig,json,error));
    return json;
}
}
TEST_SUITE(ParametricSpritePackage2DTests)
TEST_CASE(package_preserves_relative_assets_and_deduplicates_shared_textures) {
    TempTree tree;
    const auto source=tree.root/"source";
    const auto output=tree.root/"package";
    fs::create_directory(source);
    write(source/"avatars/face.pup",document());
    write(source/"textures/base.png",png());
    write(source/"textures/blink.png",png());
    write(source/"textures/mask.png",png());
    editor::ParametricSpritePackageReport2D report;
    std::string error;
    CHECK(editor::inspectParametricSpritePackage2D(source,
        "avatars/face.pup", report, error));
    CHECK_FALSE(fs::exists(output));
    CHECK_INT_EQ(report.outputPaths.size(),4);
    CHECK(report.outputPaths[0]=="avatars/face.pup");
    editor::ParametricSpritePackageReport2D packaged;
    CHECK(editor::packageParametricSprite2D(source,"avatars/face.pup",
                                            output,packaged,error));
    CHECK(error.empty());
    CHECK_INT_EQ(packaged.textureCount,3);
    CHECK(packaged.outputPaths==report.outputPaths);
    CHECK_INT_EQ(packaged.decodedRgbaBytes,192);
    CHECK(read(output/"textures/base.png")==png());
    CHECK(read(output/"textures/blink.png")==png());
    CHECK(read(output/"textures/mask.png")==png());
    ParametricSpriteRig2D restored;
    CHECK(editor::loadParametricSpriteDocument2D(
        read(output/"avatars/face.pup"),restored,error));
    CHECK_INT_EQ(restored.layer(0).variants.size(),1);
    CHECK(restored.layer(0).mesh.has_value());
    CHECK(restored.layer(0).maskTexturePath=="textures/mask.png");
    CHECK_INT_EQ(restored.layer(0).mesh->vertices.size(),3);
    CHECK_INT_EQ(restored.layerCount(),2);
    CHECK_INT_EQ(restored.presetCount(),1);
    CHECK(restored.applyPreset("blink"));
    CHECK(std::abs(restored.parameterValue(0)-1.0f)<0.0001f);
}
TEST_CASE(missing_texture_or_existing_output_never_publishes_partial_package) {
    TempTree tree;
    const auto source=tree.root/"source";
    const auto output=tree.root/"package";
    fs::create_directory(source);
    write(source/"face.json",document());
    write(source/"textures/base.png",png());
    editor::ParametricSpritePackageReport2D report;
    report.textureCount=99;
    std::string error;
    CHECK_FALSE(editor::inspectParametricSpritePackage2D(
        source,"face.json",report,error));
    CHECK_INT_EQ(report.textureCount,99);
    CHECK_FALSE(editor::packageParametricSprite2D(source,"face.json",
                                                  output,report,error));
    CHECK_FALSE(fs::exists(output));
    CHECK_FALSE(fs::exists(tree.root/"package.tmp"));
    CHECK_INT_EQ(report.textureCount,99);
    write(source/"textures/blink.png",png());
    fs::create_directory(output);
    CHECK_FALSE(editor::packageParametricSprite2D(source,"face.json",
                                                  output,report,error));
    CHECK(fs::is_empty(output));
    CHECK_INT_EQ(report.textureCount,99);
}
TEST_CASE(corrupt_image_is_rejected_before_publication) {
    TempTree tree;
    const auto source=tree.root/"source";
    const auto output=tree.root/"package";
    fs::create_directory(source);
    write(source/"face.json",document());
    write(source/"textures/base.png",png());
    auto corrupt=png();
    corrupt.resize(100);
    write(source/"textures/blink.png",corrupt);
    editor::ParametricSpritePackageReport2D report;
    report.textureCount=77;
    std::string error;
    CHECK_FALSE(editor::packageParametricSprite2D(source,"face.json",
        output,report,error));
    CHECK(error=="puppet texture cannot be fully decoded");
    CHECK_FALSE(fs::exists(output));
    CHECK_FALSE(fs::exists(tree.root/"package.tmp"));
    CHECK_INT_EQ(report.textureCount,77);
}
TEST_SUITE_END

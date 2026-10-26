#include <AY2DEditor/ParametricSpritePackage2D.h>
#include <AY2DEditor/ParametricSpriteDocument2D.h>
#include <AYTest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace ayt::ay2d;
namespace {
namespace fs=std::filesystem;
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
    face.variants.push_back({0,0.5f,"textures/blink.png"});
    PuppetLayer2D hair;
    hair.name="hair"; hair.texturePath="textures/base.png";
    CHECK(rig.load({{"blink",0,0,1}},{face,hair}));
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
    write(source/"avatars/face.json",document());
    write(source/"textures/base.png","base-data");
    write(source/"textures/blink.png","blink-data");
    editor::ParametricSpritePackageReport2D report;
    std::string error;
    CHECK(editor::packageParametricSprite2D(source,"avatars/face.json",
                                            output,report,error));
    CHECK(error.empty());
    CHECK_INT_EQ(report.textureCount,2);
    CHECK_INT_EQ(report.outputPaths.size(),3);
    CHECK(read(output/"textures/base.png")=="base-data");
    CHECK(read(output/"textures/blink.png")=="blink-data");
    ParametricSpriteRig2D restored;
    CHECK(editor::loadParametricSpriteDocument2D(
        read(output/"avatars/face.json"),restored,error));
    CHECK_INT_EQ(restored.layer(0).variants.size(),1);
    CHECK_INT_EQ(restored.layerCount(),2);
}
TEST_CASE(missing_texture_or_existing_output_never_publishes_partial_package) {
    TempTree tree;
    const auto source=tree.root/"source";
    const auto output=tree.root/"package";
    fs::create_directory(source);
    write(source/"face.json",document());
    write(source/"textures/base.png","base-data");
    editor::ParametricSpritePackageReport2D report;
    report.textureCount=99;
    std::string error;
    CHECK_FALSE(editor::packageParametricSprite2D(source,"face.json",
                                                  output,report,error));
    CHECK_FALSE(fs::exists(output));
    CHECK_FALSE(fs::exists(tree.root/"package.tmp"));
    CHECK_INT_EQ(report.textureCount,99);
    write(source/"textures/blink.png","blink-data");
    fs::create_directory(output);
    CHECK_FALSE(editor::packageParametricSprite2D(source,"face.json",
                                                  output,report,error));
    CHECK(fs::is_empty(output));
    CHECK_INT_EQ(report.textureCount,99);
}
TEST_SUITE_END

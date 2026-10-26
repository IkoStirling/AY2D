#include <AY2DEditor/ParametricSpritePackage2D.h>

#include <filesystem>
#include <iostream>
#include <string>

int main(int argc,char** argv) {
    if (argc!=4) {
        std::cerr << "usage: AY2D_PuppetPack <project-source-root> "
                     "<relative-puppet-json> <new-output-directory>\n";
        return 2;
    }
    ayt::ay2d::editor::ParametricSpritePackageReport2D report;
    std::string error;
    if (!ayt::ay2d::editor::packageParametricSprite2D(
            std::filesystem::path(argv[1]),std::filesystem::path(argv[2]),
            std::filesystem::path(argv[3]),report,error)) {
        std::cerr << "puppet package failed: " << error << '\n';
        return 1;
    }
    std::cout << "packaged " << report.outputPaths.size() << " files, "
              << report.textureCount << " unique textures, "
              << report.decodedRgbaBytes << " decoded RGBA bytes\n";
    return 0;
}

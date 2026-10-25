#include <AY2DEditor/RoomAssemblyCookTree2D.h>

#include <iostream>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: AY2D_RoomCookTree source-dir output-dir\n";
        return 2;
    }
    ayt::ay2d::editor::RoomAssemblyCookTreeReport2D report;
    std::string error;
    if (!ayt::ay2d::editor::cookRoomAssemblyTree2D(
            argv[1], argv[2], report, error)) {
        std::cerr << "room tree cook failed: " << error << '\n';
        return 2;
    }
    std::cout << "cooked " << report.recipeCount << " rooms, "
              << report.cookedBytes << " bytes\n";
    return 0;
}

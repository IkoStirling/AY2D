#include <AY2DEditor/RoomAssemblyCookTree2D.h>
#include <AY2DEditor/RoomAssemblyCook2D.h>
#include <AY2DEditor/RoomAssemblyDocument2D.h>
#include <AYTest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace ayt::ay2d;
using namespace ayt::ay2d::editor;

namespace {
namespace fs = std::filesystem;

struct TestRoot {
    fs::path path = fs::current_path() /
        ("room-cook-tree-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    TestRoot() { fs::create_directory(path); }
    ~TestRoot() {
        std::error_code error;
        if (fs::is_directory(fs::symlink_status(path, error)) && !error)
            fs::remove_all(path, error);
    }
};

bool writeText(const fs::path& path, const std::string& value) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    return static_cast<bool>(output.write(value.data(),
                                          static_cast<std::streamsize>(value.size())));
}

RoomAssemblyConfig2D recipe(const std::string& world) {
    RoomTemplate2D room;
    room.id = "plain";
    room.width = room.height = 7;
    room.northCol = room.eastRow = room.southCol = room.westRow = 3;
    room.cells.assign(49, 1);
    for (std::uint32_t y = 1; y < 6; ++y)
        for (std::uint32_t x = 1; x < 6; ++x)
            room.cells[y * 7 + x] = 0;
    RoomAssemblyConfig2D config;
    config.worldId = world;
    config.seed = 42;
    config.roomColumns = config.roomRows = 2;
    config.templates = {room};
    config.startRoom = 1;
    config.exitRoom = 2;
    return config;
}

} // namespace

TEST_SUITE(RoomAssemblyCookTree2DTests)

TEST_CASE(RoomTreeCookPublishesAllOrNothingAndKeepsRelativePaths) {
    TestRoot workspace;
    const auto source = workspace.path / "source";
    const auto output = workspace.path / "cooked";
    std::string first, second, error;
    CHECK(saveRoomAssemblyDocument2D(recipe("tree-a"), first, error));
    CHECK(saveRoomAssemblyDocument2D(recipe("tree-b"), second, error));
    CHECK(writeText(source / "A/one.ayrooms.json", first));
    CHECK(writeText(source / "B/deep/two.ayrooms.json", second));
    CHECK(writeText(source / "notes.txt", "ignored"));

    RoomAssemblyCookTreeReport2D report;
    CHECK(cookRoomAssemblyTree2D(source, output, report, error));
    CHECK(error.empty());
    CHECK_INT_EQ(2u, report.recipeCount);
    CHECK(report.cookedBytes > 40u);
    CHECK(report.cookedPaths == std::vector<std::string>(
        {"A/one.rmb", "B/deep/two.rmb"}));
    for (const auto& path : report.cookedPaths) {
        const auto cooked = output / path;
        CHECK(fs::is_regular_file(cooked));
        std::ifstream input(cooked, std::ios::binary);
        const std::vector<std::uint8_t> bytes{
            std::istreambuf_iterator<char>(input),
            std::istreambuf_iterator<char>()};
        RoomAssemblyConfig2D decoded;
        CHECK(decodeRoomAssemblyCooked2D(bytes, decoded, error));
        CHECK(decoded.startRoom == 1u && decoded.exitRoom == 2u);
    }
    CHECK(!fs::exists(output / "notes.txt"));
    CHECK_FALSE(cookRoomAssemblyTree2D(source, output, report, error));
    CHECK_INT_EQ(2u, report.recipeCount);
    CHECK(fs::is_regular_file(output / "A/one.rmb"));

    CHECK(writeText(source / "B/invalid.ayrooms.json", "broken"));
    const auto rejected = workspace.path / "rejected";
    CHECK_FALSE(cookRoomAssemblyTree2D(source, rejected, report, error));
    CHECK(!error.empty());
    CHECK(!fs::exists(rejected));
    CHECK(!fs::exists(fs::path(rejected.string() + ".tmp")));
    CHECK_INT_EQ(2u, report.recipeCount);
}

TEST_SUITE_END

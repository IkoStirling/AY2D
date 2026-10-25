#include <AY2D/RoomAssembly2D.h>
#include <AY2D/TilemapCollisionAdapter.h>
#include <AY2DEditor/RoomAssemblyDocument2D.h>

#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <set>
#include <string>

using namespace ayt::ay2d;

namespace {
RoomTemplate2D room(const char* id, bool cover) {
    RoomTemplate2D result;
    result.id = id;
    result.width = result.height = 7;
    result.northCol = result.southCol = result.eastRow = result.westRow = 3;
    result.cells.assign(49, 1);
    for (std::uint32_t y = 1; y < 6; ++y)
        for (std::uint32_t x = 1; x < 6; ++x) result.cells[y * 7 + x] = 0;
    if (cover) result.cells[1 * 7 + 1] = 1;
    if (cover) result.markers.push_back({"stash", "object/cache", {2, 2}});
    return result;
}

void draw(const Tilemap& map, const RoomLevel2D& level, TileCoord player,
          bool rewardTaken, const std::set<std::string>& discovered) {
    for (std::uint32_t y = 0; y < map.rows; ++y) {
        for (std::uint32_t x = 0; x < map.cols; ++x) {
            const TileCoord cell{static_cast<std::int32_t>(x), static_cast<std::int32_t>(y)};
            char display = map.getTile(cell) == level.wallTileId ? '#'
                : map.getTile(cell) == level.gateTileId ? 'G' : '.';
            for (const auto& marker : level.markers)
                if (marker.cell.x == cell.x && marker.cell.y == cell.y
                    && !discovered.contains(marker.persistentId)) display = 'M';
            if (cell.x == level.reward.x && cell.y == level.reward.y && !rewardTaken) display = 'R';
            if (cell.x == level.exit.x && cell.y == level.exit.y) display = 'E';
            if (cell.x == player.x && cell.y == player.y) display = '@';
            std::cout << display;
        }
        std::cout << '\n';
    }
}
} // namespace

int main(int argc, char** argv) {
    RoomAssemblyConfig2D config;
    config.worldId = "room-walk";
    config.roomColumns = 3;
    config.roomRows = 1;
    config.templates = {room("plain", false), room("cover", true)};
    config.templates[1].selectionWeight = 0; // authored terminal room only
    config.fixedTemplates = {{0, "plain"}, {2, "cover"}};
    if (argc == 3 && std::string(argv[1]) == "--recipe") {
        std::ifstream input(argv[2], std::ios::binary | std::ios::ate);
        if (!input) { std::cerr << "cannot open recipe\n"; return 2; }
        const std::streamoff length = input.tellg();
        if (length < 0 || length > 4 * 1024 * 1024) {
            std::cerr << "recipe exceeds 4 MiB\n";
            return 2;
        }
        input.seekg(0);
        std::string text(static_cast<std::size_t>(length), '\0');
        if (!input.read(text.data(), length)) {
            std::cerr << "cannot read recipe\n";
            return 2;
        }
        std::string error;
        if (!ayt::ay2d::editor::loadRoomAssemblyDocument2D(text, config, error)) {
            std::cerr << "invalid recipe: " << error << '\n';
            return 2;
        }
        const std::array<std::uint64_t, 1> seeds{config.seed};
        const auto audit = auditRoomAssemblySeeds2D(config, seeds);
        if (!audit.valid) {
            std::cerr << "recipe seed audit failed: " << audit.diagnostic << '\n';
            return 2;
        }
    } else if (argc == 2) {
        try { config.seed = std::stoull(argv[1]); }
        catch (...) { std::cerr << "invalid seed\n"; return 2; }
    } else if (argc != 1) {
        std::cerr << "usage: AY2D_RoomWalk [seed | --recipe path]\n";
        return 2;
    }
    const auto level = assembleRoomLevel2D(config);
    if (level.usedFallback) std::cout << "fallback: " << level.diagnostic << '\n';
    Tilemap map;
    if (!applyRoomLevelToTilemap2D(level, map, 1, 1)) return 2;
    TilemapCollisionQueryAdapter collision(map);
    TileCoord player = level.start;
    bool rewardTaken = false;
    std::set<std::string> discovered;
    std::cout << "seed " << config.seed << "  identity " << level.generationId
              << "\nMove with WASD, q to quit. Collect R, open G, reach E.\n";
    for (;;) {
        draw(map, level, player, rewardTaken, discovered);
        if (player.x == level.exit.x && player.y == level.exit.y && rewardTaken) {
            std::cout << "exit reached\n";
            return 0;
        }
        std::cout << "> " << std::flush;
        std::string input;
        if (!std::getline(std::cin, input) || input == "q") return 0;
        TileCoord next = player;
        if (input == "w") --next.y;
        else if (input == "a") --next.x;
        else if (input == "s") ++next.y;
        else if (input == "d") ++next.x;
        else continue;
        if (!map.isInRange(next)) continue;
        if (next.x == level.gate.x && next.y == level.gate.y && rewardTaken) {
            TileRect changed;
            if (!editRoomTile2D(level, map, level.gate, level.floorTileId, changed))
                return 2;
            // A Physics2DBridge consumer passes changed to
            // ChunkedTileCollisionBody2D::rebuildRegion at this boundary.
        }
        if (collision.flagsAt(next) == CollisionFlags::Solid) continue;
        player = next;
        for (const auto& marker : level.markers)
            if (marker.cell.x == player.x && marker.cell.y == player.y
                && discovered.insert(marker.persistentId).second)
                std::cout << "found " << marker.kind << ' '
                          << marker.persistentId << '\n';
        if (player.x == level.reward.x && player.y == level.reward.y && !rewardTaken) {
            rewardTaken = true;
            std::cout << "collected " << level.rewardId << '\n';
        }
    }
}

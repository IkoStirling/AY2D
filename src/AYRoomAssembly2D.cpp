#include <AY2D/RoomAssembly2D.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <locale>
#include <queue>
#include <set>
#include <sstream>
#include <utility>

namespace ayt::ay2d {
namespace {

constexpr std::uint64_t kFnvOffset = 14695981039346656037ull;
constexpr std::uint64_t kFnvPrime = 1099511628211ull;

void hashByte(std::uint64_t& hash, std::uint8_t value) noexcept {
    hash = (hash ^ value) * kFnvPrime;
}

void hashWord(std::uint64_t& hash, std::uint64_t value) noexcept {
    for (unsigned i = 0; i < 8; ++i) hashByte(hash, static_cast<std::uint8_t>(value >> (i * 8)));
}

std::uint64_t nextRandom(std::uint64_t& state) noexcept {
    state ^= state >> 12;
    state ^= state << 25;
    state ^= state >> 27;
    return state * 2685821657736338717ull;
}

std::string hex64(std::uint64_t value) {
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::hex << std::setfill('0') << std::setw(16) << value;
    return stream.str();
}

bool validWorldId(const std::string& id) noexcept {
    if (id.empty() || id.size() > 80 || id.front() == '/' || id.back() == '/') return false;
    for (const auto c : id) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
            || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '/')) return false;
    }
    return id.find("//") == std::string::npos;
}

bool validMarkerId(const std::string& id) noexcept {
    if (id.empty() || id.size() > 64) return false;
    return std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
            || (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}

bool validMarkerProperties(const std::map<std::string, std::string>& properties) noexcept {
    if (properties.size() > 16) return false;
    for (const auto& [key, value] : properties) {
        if (!validMarkerId(key) || value.size() > 256
            || std::any_of(value.begin(), value.end(), [](unsigned char c) {
                return c < 0x20 || c == 0x7f;
            })) return false;
    }
    return true;
}

std::size_t index(std::uint32_t width, std::uint32_t x, std::uint32_t y) noexcept {
    return static_cast<std::size_t>(y) * width + x;
}

bool blockedEdge(const RoomAssemblyConfig2D& config, std::uint32_t a,
                 std::uint32_t b) noexcept {
    const auto edge = std::pair{std::min(a, b), std::max(a, b)};
    return std::binary_search(config.blockedConnections.begin(),
                              config.blockedConnections.end(), edge);
}

bool validTemplate(const RoomTemplate2D& room, std::string& error) {
    if (room.selectionWeight > 1000) {
        error = "room selection weight exceeds 1000";
        return false;
    }
    if (room.minInstances > 256 || room.maxInstances > 256
        || (room.maxInstances && room.minInstances > room.maxInstances)) {
        error = "invalid room occurrence bounds";
        return false;
    }
    if (!validWorldId(room.id) || room.id.size() > 64
        || room.width < 5 || room.width > 15
        || room.height < 5 || room.height > 15
        || room.cells.size() != static_cast<std::size_t>(room.width) * room.height
        || room.northCol == 0 || room.northCol >= room.width - 1
        || room.southCol != room.northCol
        || room.eastRow == 0 || room.eastRow >= room.height - 1
        || room.westRow != room.eastRow) {
        error = "invalid room dimensions or connector offsets";
        return false;
    }
    for (std::uint32_t y = 0; y < room.height; ++y) {
        for (std::uint32_t x = 0; x < room.width; ++x) {
            const auto cell = room.cells[index(room.width, x, y)];
            if (cell > 1 || ((x == 0 || y == 0 || x + 1 == room.width
                || y + 1 == room.height) && cell != 1)) {
                error = "room cells must use floor/wall with closed boundary";
                return false;
            }
        }
    }
    const std::array<TileCoord, 5> points{{
        {static_cast<std::int32_t>(room.width / 2), static_cast<std::int32_t>(room.height / 2)},
        {static_cast<std::int32_t>(room.northCol), 1},
        {static_cast<std::int32_t>(room.width - 2), static_cast<std::int32_t>(room.eastRow)},
        {static_cast<std::int32_t>(room.southCol), static_cast<std::int32_t>(room.height - 2)},
        {1, static_cast<std::int32_t>(room.westRow)}}};
    for (const auto& p : points) {
        if (room.cells[index(room.width, static_cast<std::uint32_t>(p.x),
                             static_cast<std::uint32_t>(p.y))] != 0) {
            error = "room center and connector approaches must be floor";
            return false;
        }
    }
    std::vector<std::uint8_t> seen(room.cells.size(), 0);
    std::queue<TileCoord> frontier;
    frontier.push(points.front());
    seen[index(room.width, static_cast<std::uint32_t>(points.front().x),
               static_cast<std::uint32_t>(points.front().y))] = 1;
    constexpr std::array<TileCoord, 4> steps{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
    while (!frontier.empty()) {
        const auto p = frontier.front(); frontier.pop();
        for (const auto& d : steps) {
            const auto x = p.x + d.x, y = p.y + d.y;
            if (x < 0 || y < 0 || x >= static_cast<std::int32_t>(room.width)
                || y >= static_cast<std::int32_t>(room.height)) continue;
            const auto at = index(room.width, static_cast<std::uint32_t>(x),
                                  static_cast<std::uint32_t>(y));
            if (room.cells[at] == 0 && !seen[at]) {
                seen[at] = 1;
                frontier.push({x, y});
            }
        }
    }
    for (const auto& p : points) {
        if (!seen[index(room.width, static_cast<std::uint32_t>(p.x),
                        static_cast<std::uint32_t>(p.y))]) {
            error = "room connector is disconnected from its center";
            return false;
        }
    }
    for (const auto* anchor : {&room.startCell, &room.rewardCell,
                               &room.exitCell}) {
        if (!anchor->has_value()) continue;
        const auto p = **anchor;
        if (p.x <= 0 || p.y <= 0
            || p.x >= static_cast<std::int32_t>(room.width - 1)
            || p.y >= static_cast<std::int32_t>(room.height - 1)
            || !seen[index(room.width, static_cast<std::uint32_t>(p.x),
                           static_cast<std::uint32_t>(p.y))]) {
            error = "room role anchor must be on reachable interior floor";
            return false;
        }
    }
    if (room.markers.size() > 32) {
        error = "room marker budget exceeded";
        return false;
    }
    std::set<std::string> markerIds;
    std::set<std::pair<std::int32_t, std::int32_t>> markerCells;
    for (const auto& marker : room.markers) {
        if (!validMarkerId(marker.id) || !validWorldId(marker.kind)
            || !validMarkerProperties(marker.properties)
            || !markerIds.insert(marker.id).second
            || !markerCells.emplace(marker.cell.x, marker.cell.y).second
            || marker.cell.x <= 0 || marker.cell.y <= 0
            || marker.cell.x >= static_cast<std::int32_t>(room.width - 1)
            || marker.cell.y >= static_cast<std::int32_t>(room.height - 1)) {
            error = "invalid room marker identity or position";
            return false;
        }
        const auto at = index(room.width,
            static_cast<std::uint32_t>(marker.cell.x),
            static_cast<std::uint32_t>(marker.cell.y));
        if (room.cells[at] != 0 || !seen[at]) {
            error = "room marker must be on reachable interior floor";
            return false;
        }
        for (const auto* anchor : {&room.startCell, &room.rewardCell,
                                   &room.exitCell})
            if (anchor->has_value() && marker.cell.x == (*anchor)->x
                && marker.cell.y == (*anchor)->y) {
                error = "room marker overlaps an authored role anchor";
                return false;
            }
    }
    return true;
}

bool validConfig(const RoomAssemblyConfig2D& config, std::string& error) {
    if (!validWorldId(config.worldId) || config.version != 1
        || config.roomColumns == 0 || config.roomColumns > 16
        || config.roomRows == 0 || config.roomRows > 16
        || config.roomColumns * config.roomRows < 3
        || config.extraConnections > 32
        || config.templates.empty() || config.templates.size() > 16
        || config.floorTileId > 65535 || config.wallTileId > 65535
        || config.gateTileId > 65535
        || config.floorTileId == config.wallTileId
        || config.floorTileId == config.gateTileId
        || config.wallTileId == config.gateTileId) {
        error = "invalid room assembly config";
        return false;
    }
    if (config.blockedConnections.size() > 480) {
        error = "too many blocked room connections";
        return false;
    }
    const auto slots = config.roomColumns * config.roomRows;
    const auto startRoom = config.startRoom.value_or(0);
    const auto exitRoom = config.exitRoom.value_or(slots - 1);
    if (startRoom >= slots || exitRoom >= slots || startRoom == exitRoom
        || (startRoom / config.roomColumns == exitRoom / config.roomColumns
            && (startRoom + 1 == exitRoom || exitRoom + 1 == startRoom))
        || startRoom + config.roomColumns == exitRoom
        || exitRoom + config.roomColumns == startRoom) {
        error = "start and exit rooms must be distinct nonadjacent slots";
        return false;
    }
    for (std::size_t i = 0; i < config.blockedConnections.size(); ++i) {
        const auto [a, b] = config.blockedConnections[i];
        if (a >= b || b >= slots
            || !((b == a + 1 && a / config.roomColumns == b / config.roomColumns)
                 || b == a + config.roomColumns)
            || (i && !(config.blockedConnections[i - 1]
                        < config.blockedConnections[i]))) {
            error = "blocked room connections must be sorted unique adjacent pairs";
            return false;
        }
    }
    if (config.requiredConnections.size() >= slots) {
        error = "too many required room connections";
        return false;
    }
    std::vector<std::uint32_t> requiredParent(slots);
    for (std::uint32_t slot = 0; slot < slots; ++slot)
        requiredParent[slot] = slot;
    const auto rootOf = [&](std::uint32_t slot) {
        while (requiredParent[slot] != slot) slot = requiredParent[slot];
        return slot;
    };
    for (std::size_t i = 0; i < config.requiredConnections.size(); ++i) {
        const auto [a, b] = config.requiredConnections[i];
        if (a >= b || b >= slots
            || !((b == a + 1 && a / config.roomColumns == b / config.roomColumns)
                 || b == a + config.roomColumns)
            || (i && !(config.requiredConnections[i - 1]
                        < config.requiredConnections[i]))
            || blockedEdge(config, a, b)) {
            error = "required room connections must be sorted unique open adjacent pairs";
            return false;
        }
        const auto first = rootOf(a), second = rootOf(b);
        if (first == second) {
            error = "required room connections form a cycle";
            return false;
        }
        requiredParent[second] = first;
    }
    if (!config.blockedConnections.empty()) {
        std::vector<std::uint8_t> reached(slots, 0);
        std::vector<std::uint32_t> frontier{0};
        reached[0] = 1;
        for (std::size_t head = 0; head < frontier.size(); ++head) {
            const auto at = frontier[head];
            const auto x = at % config.roomColumns, y = at / config.roomColumns;
            const auto visit = [&](std::uint32_t next) {
                if (!reached[next] && !blockedEdge(config, at, next)) {
                    reached[next] = 1;
                    frontier.push_back(next);
                }
            };
            if (x > 0) visit(at - 1);
            if (x + 1 < config.roomColumns) visit(at + 1);
            if (y > 0) visit(at - config.roomColumns);
            if (y + 1 < config.roomRows) visit(at + config.roomColumns);
        }
        if (frontier.size() != slots) {
            error = "blocked room connections disconnect the level";
            return false;
        }
    }
    const auto& first = config.templates.front();
    for (std::size_t i = 0; i < config.templates.size(); ++i) {
        const auto& room = config.templates[i];
        if (!validTemplate(room, error)) return false;
        if (room.width != first.width || room.height != first.height
            || room.northCol != first.northCol || room.eastRow != first.eastRow) {
            error = "templates must share room and connector dimensions";
            return false;
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (config.templates[j].id == room.id) {
                error = "duplicate room template id";
                return false;
            }
        }
    }
    if (std::none_of(config.templates.begin(), config.templates.end(),
        [](const RoomTemplate2D& room) { return room.selectionWeight > 0; })) {
        error = "at least one room template needs positive selection weight";
        return false;
    }
    for (const auto& [index, templateId] : config.fixedTemplates) {
        if (index >= config.roomColumns * config.roomRows
            || std::none_of(config.templates.begin(), config.templates.end(),
                [&](const RoomTemplate2D& room) { return room.id == templateId; })) {
            error = "fixed room refers to an unknown slot or template";
            return false;
        }
    }
    if (config.portalLinks.size() > 64) {
        error = "too many room portal links";
        return false;
    }
    std::string_view previousPortal;
    for (const auto& link : config.portalLinks) {
        if (!validMarkerId(link.id) || (!previousPortal.empty()
                && link.id <= previousPortal)
            || link.fromRoom >= slots || link.toRoom >= slots
            || !validMarkerId(link.fromMarker)
            || !validMarkerId(link.toMarker)
            || link.clockwiseQuarterTurns > 3) {
            error = "invalid room portal link identity or slots";
            return false;
        }
        previousPortal = link.id;
        const auto endpointExists = [&](std::uint32_t slot,
                                        const std::string& markerId) {
            const auto pinned = config.fixedTemplates.find(slot);
            if (pinned == config.fixedTemplates.end()) return false;
            const auto room = std::find_if(config.templates.begin(),
                config.templates.end(), [&](const RoomTemplate2D& candidate) {
                    return candidate.id == pinned->second;
                });
            return room != config.templates.end()
                && std::any_of(room->markers.begin(), room->markers.end(),
                    [&](const RoomMarkerTemplate2D& marker) {
                        return marker.id == markerId;
                    });
        };
        if (!endpointExists(link.fromRoom, link.fromMarker)
            || !endpointExists(link.toRoom, link.toMarker)) {
            error = "room portal endpoints need pinned templates and markers";
            return false;
        }
    }
    const auto roomCount = config.roomColumns * config.roomRows;
    std::vector<std::uint32_t> fixedCounts(config.templates.size(), 0);
    for (const auto& [slot, templateId] : config.fixedTemplates) {
        (void)slot;
        const auto found = std::find_if(config.templates.begin(), config.templates.end(),
            [&](const RoomTemplate2D& room) { return room.id == templateId; });
        ++fixedCounts[static_cast<std::size_t>(found - config.templates.begin())];
    }
    std::uint32_t needed = 0, available = 0;
    for (std::size_t i = 0; i < config.templates.size(); ++i) {
        const auto& room = config.templates[i];
        if (room.minInstances > roomCount
            || (room.maxInstances && fixedCounts[i] > room.maxInstances)
            || (room.selectionWeight == 0 && fixedCounts[i] < room.minInstances)) {
            error = "room occurrence bounds conflict with fixed placements";
            return false;
        }
        needed += room.minInstances > fixedCounts[i]
            ? room.minInstances - fixedCounts[i] : 0;
        if (room.selectionWeight > 0)
            available += (room.maxInstances ? room.maxInstances : roomCount) - fixedCounts[i];
    }
    const auto freeSlots = roomCount - static_cast<std::uint32_t>(config.fixedTemplates.size());
    if (needed > freeSlots || available < freeSlots) {
        error = "room occurrence bounds cannot fill the level";
        return false;
    }
    return true;
}

std::uint64_t contentFingerprint(const RoomAssemblyConfig2D& config) noexcept {
    std::uint64_t hash = kFnvOffset;
    hashWord(hash, config.version);
    hashWord(hash, config.roomColumns);
    hashWord(hash, config.roomRows);
    hashWord(hash, config.floorTileId);
    hashWord(hash, config.wallTileId);
    hashWord(hash, config.gateTileId);
    for (const auto& room : config.templates) {
        for (const auto c : room.id) hashByte(hash, static_cast<std::uint8_t>(c));
        hashByte(hash, 0);
        hashWord(hash, room.width); hashWord(hash, room.height);
        hashWord(hash, room.northCol); hashWord(hash, room.eastRow);
        for (const auto cell : room.cells) hashByte(hash, cell);
        if (!room.markers.empty()) {
            hashWord(hash, room.markers.size());
            for (const auto& marker : room.markers) {
                for (const auto c : marker.id)
                    hashByte(hash, static_cast<std::uint8_t>(c));
                hashByte(hash, 0);
                for (const auto c : marker.kind)
                    hashByte(hash, static_cast<std::uint8_t>(c));
                hashByte(hash, 0);
                hashWord(hash, static_cast<std::uint32_t>(marker.cell.x));
                hashWord(hash, static_cast<std::uint32_t>(marker.cell.y));
                if (!marker.properties.empty()) {
                    hashByte(hash, 0xfb);
                    hashWord(hash, marker.properties.size());
                    for (const auto& [key, value] : marker.properties) {
                        hashWord(hash, key.size());
                        for (const auto c : key)
                            hashByte(hash, static_cast<std::uint8_t>(c));
                        hashWord(hash, value.size());
                        for (const auto c : value)
                            hashByte(hash, static_cast<std::uint8_t>(c));
                    }
                }
            }
        }
        const auto hashAnchor = [&](const std::optional<TileCoord>& anchor,
                                    std::uint8_t tag) {
            if (!anchor) return;
            hashByte(hash, tag);
            hashWord(hash, static_cast<std::uint32_t>(anchor->x));
            hashWord(hash, static_cast<std::uint32_t>(anchor->y));
        };
        hashAnchor(room.startCell, 0xf9);
        hashAnchor(room.rewardCell, 0xf8);
        hashAnchor(room.exitCell, 0xf7);
        if (room.selectionWeight != 1) {
            hashByte(hash, 0xfe);
            hashWord(hash, room.selectionWeight);
        }
        if (room.minInstances || room.maxInstances) {
            hashByte(hash, 0xfd);
            hashWord(hash, room.minInstances);
            hashWord(hash, room.maxInstances);
        }
    }
    if (!config.fixedTemplates.empty()) {
        hashWord(hash, config.fixedTemplates.size());
        for (const auto& [index, templateId] : config.fixedTemplates) {
            hashWord(hash, index);
            for (const auto c : templateId) hashByte(hash, static_cast<std::uint8_t>(c));
            hashByte(hash, 0);
        }
    }
    if (config.extraConnections) {
        hashByte(hash, 0xfc);
        hashWord(hash, config.extraConnections);
    }
    if (!config.blockedConnections.empty()) {
        hashByte(hash, 0xfb);
        hashWord(hash, config.blockedConnections.size());
        for (const auto& [a, b] : config.blockedConnections) {
            hashWord(hash, a);
            hashWord(hash, b);
        }
    }
    if (!config.requiredConnections.empty()) {
        hashByte(hash, 0xfa);
        hashWord(hash, config.requiredConnections.size());
        for (const auto& [a, b] : config.requiredConnections) {
            hashWord(hash, a);
            hashWord(hash, b);
        }
    }
    const auto roomCount = config.roomColumns * config.roomRows;
    const auto startRoom = config.startRoom.value_or(0);
    const auto exitRoom = config.exitRoom.value_or(roomCount - 1);
    if (startRoom != 0 || exitRoom + 1 != roomCount) {
        hashByte(hash, 0xf6);
        hashWord(hash, startRoom);
        hashWord(hash, exitRoom);
    }
    if (!config.portalLinks.empty()) {
        hashByte(hash, 0xf5);
        hashWord(hash, config.portalLinks.size());
        for (const auto& link : config.portalLinks) {
            for (const auto* value : {&link.id, &link.fromMarker,
                                      &link.toMarker}) {
                hashWord(hash, value->size());
                for (const auto c : *value)
                    hashByte(hash, static_cast<std::uint8_t>(c));
            }
            hashWord(hash, link.fromRoom);
            hashWord(hash, link.toRoom);
            hashByte(hash, link.bidirectional ? 1 : 0);
            if (link.clockwiseQuarterTurns != 0) {
                hashByte(hash, 0xf6);
                hashByte(hash, static_cast<std::uint8_t>(link.clockwiseQuarterTurns));
            }
        }
    }
    return hash;
}

RoomTemplate2D fallbackTemplate() {
    RoomTemplate2D room;
    room.id = "safe-room";
    room.width = room.height = 5;
    room.northCol = room.southCol = room.eastRow = room.westRow = 2;
    room.cells.assign(25, 1);
    for (std::uint32_t y = 1; y < 4; ++y)
        for (std::uint32_t x = 1; x < 4; ++x) room.cells[index(5, x, y)] = 0;
    return room;
}

RoomLevel2D build(const RoomAssemblyConfig2D& config) {
    RoomLevel2D result;
    const auto roomWidth = config.templates.front().width;
    const auto roomHeight = config.templates.front().height;
    const auto roomCount = config.roomColumns * config.roomRows;
    const auto startRoom = config.startRoom.value_or(0);
    const auto exitRoom = config.exitRoom.value_or(roomCount - 1);
    result.width = config.roomColumns * (roomWidth - 1) + 1;
    result.height = config.roomRows * (roomHeight - 1) + 1;
    result.floorTileId = config.floorTileId;
    result.wallTileId = config.wallTileId;
    result.gateTileId = config.gateTileId;
    result.version = config.version;
    result.seed = config.seed;
    result.generationId = config.worldId + "/rooms-v1/" + hex64(config.seed)
        + "/" + hex64(contentFingerprint(config));
    result.cells.assign(static_cast<std::size_t>(result.width) * result.height, 1);
    std::uint64_t random = config.seed ^ 0x9e3779b97f4a7c15ull;
    if (random == 0) random = 0x6a09e667f3bcc909ull;
    std::uint32_t totalWeight = 0;
    for (const auto& room : config.templates)
        totalWeight += room.selectionWeight;
    const bool boundedSelection = std::any_of(config.templates.begin(), config.templates.end(),
        [](const RoomTemplate2D& room) {
            return room.minInstances != 0 || room.maxInstances != 0;
        });
    std::vector<std::uint32_t> counts(config.templates.size(), 0);
    for (const auto& [slot, templateId] : config.fixedTemplates) {
        (void)slot;
        const auto found = std::find_if(config.templates.begin(), config.templates.end(),
            [&](const RoomTemplate2D& room) { return room.id == templateId; });
        ++counts[static_cast<std::size_t>(found - config.templates.begin())];
    }
    std::uint32_t freeRemaining = roomCount
        - static_cast<std::uint32_t>(config.fixedTemplates.size());
    std::vector<std::array<TileCoord, 3>> roleAnchors;
    roleAnchors.reserve(roomCount);
    for (std::uint32_t i = 0; i < roomCount; ++i) {
        const auto roll = nextRandom(random);
        auto selection = roll % totalWeight;
        std::size_t randomTemplateIndex = 0;
        const auto fixed = config.fixedTemplates.find(i);
        if (fixed == config.fixedTemplates.end() && boundedSelection) {
            std::uint32_t needed = 0, eligibleWeight = 0;
            for (std::size_t j = 0; j < config.templates.size(); ++j)
                if (config.templates[j].minInstances > counts[j])
                    needed += config.templates[j].minInstances - counts[j];
            for (std::size_t j = 0; j < config.templates.size(); ++j) {
                const auto& room = config.templates[j];
                if (room.selectionWeight == 0
                    || (room.maxInstances && counts[j] >= room.maxInstances)
                    || (needed == freeRemaining && counts[j] >= room.minInstances))
                    continue;
                eligibleWeight += room.selectionWeight;
            }
            if (!eligibleWeight) return {};
            selection = roll % eligibleWeight;
            for (; randomTemplateIndex < config.templates.size(); ++randomTemplateIndex) {
                const auto& room = config.templates[randomTemplateIndex];
                if (room.selectionWeight == 0
                    || (room.maxInstances && counts[randomTemplateIndex] >= room.maxInstances)
                    || (needed == freeRemaining
                        && counts[randomTemplateIndex] >= room.minInstances))
                    continue;
                if (selection < room.selectionWeight) break;
                selection -= room.selectionWeight;
            }
            --freeRemaining;
        } else {
            for (; randomTemplateIndex < config.templates.size(); ++randomTemplateIndex) {
                if (selection < config.templates[randomTemplateIndex].selectionWeight) break;
                selection -= config.templates[randomTemplateIndex].selectionWeight;
            }
        }
        const auto templateIndex = fixed == config.fixedTemplates.end()
            ? randomTemplateIndex
            : static_cast<std::size_t>(std::find_if(config.templates.begin(),
                config.templates.end(), [&](const RoomTemplate2D& room) {
                    return room.id == fixed->second;
                }) - config.templates.begin());
        if (templateIndex >= config.templates.size()) return {};
        if (fixed == config.fixedTemplates.end()) ++counts[templateIndex];
        const auto& authored = config.templates[templateIndex];
        const std::uint32_t rx = i % config.roomColumns, ry = i / config.roomColumns;
        const std::uint32_t ox = rx * (roomWidth - 1), oy = ry * (roomHeight - 1);
        result.rooms.push_back({authored.id,
            result.generationId + "/room/" + std::to_string(i),
            {static_cast<std::int32_t>(rx), static_cast<std::int32_t>(ry)},
            {static_cast<std::int32_t>(ox), static_cast<std::int32_t>(oy)}});
        const TileCoord center{static_cast<std::int32_t>(roomWidth / 2),
                               static_cast<std::int32_t>(roomHeight / 2)};
        roleAnchors.push_back({authored.startCell.value_or(center),
                               authored.rewardCell.value_or(center),
                               authored.exitCell.value_or(center)});
        for (const auto& marker : authored.markers)
            result.markers.push_back({
                result.rooms.back().persistentId + "/marker/" + marker.id,
                marker.kind,
                {static_cast<std::int32_t>(ox) + marker.cell.x,
                 static_cast<std::int32_t>(oy) + marker.cell.y}, i,
                marker.properties});
        for (std::uint32_t y = 0; y < roomHeight; ++y)
            for (std::uint32_t x = 0; x < roomWidth; ++x)
                result.cells[index(result.width, ox + x, oy + y)] =
                    authored.cells[index(roomWidth, x, y)];
    }
    std::vector<std::int32_t> parent(roomCount, -1);
    const auto doorway = [&](std::uint32_t from, std::uint32_t to) {
        const auto& a = result.rooms[from];
        const auto& b = result.rooms[to];
        if (a.grid.x != b.grid.x) {
            const auto left = a.grid.x < b.grid.x ? from : to;
            return TileCoord{result.rooms[left].origin.x
                    + static_cast<std::int32_t>(roomWidth - 1),
                result.rooms[left].origin.y
                    + static_cast<std::int32_t>(config.templates.front().eastRow)};
        }
        const auto top = a.grid.y < b.grid.y ? from : to;
        return TileCoord{result.rooms[top].origin.x
                + static_cast<std::int32_t>(config.templates.front().southCol),
            result.rooms[top].origin.y
                + static_cast<std::int32_t>(roomHeight - 1)};
    };
    if (config.requiredConnections.empty()) {
        std::vector<std::uint8_t> visited(roomCount, 0);
        std::vector<std::uint32_t> stack{startRoom};
        visited[startRoom] = 1;
        while (!stack.empty()) {
            const auto from = stack.back();
            const auto rx = from % config.roomColumns, ry = from / config.roomColumns;
            std::array<std::uint32_t, 4> choices{};
            std::uint32_t count = 0;
            if (rx > 0 && !visited[from - 1]
                && !blockedEdge(config, from, from - 1)) choices[count++] = from - 1;
            if (rx + 1 < config.roomColumns && !visited[from + 1]
                && !blockedEdge(config, from, from + 1)) choices[count++] = from + 1;
            if (ry > 0 && !visited[from - config.roomColumns]
                && !blockedEdge(config, from, from - config.roomColumns))
                choices[count++] = from - config.roomColumns;
            if (ry + 1 < config.roomRows && !visited[from + config.roomColumns]
                && !blockedEdge(config, from, from + config.roomColumns))
                choices[count++] = from + config.roomColumns;
            if (count == 0) { stack.pop_back(); continue; }
            const auto to = choices[nextRandom(random) % count];
            parent[to] = static_cast<std::int32_t>(from);
            visited[to] = 1;
            stack.push_back(to);
            const auto door = doorway(from, to);
            result.connections.push_back({from, to, door});
            result.cells[index(result.width, static_cast<std::uint32_t>(door.x),
                               static_cast<std::uint32_t>(door.y))] = 0;
        }
    } else {
        std::vector<std::uint32_t> forest(roomCount);
        for (std::uint32_t room = 0; room < roomCount; ++room) forest[room] = room;
        const auto rootOf = [&](std::uint32_t room) {
            while (forest[room] != room) room = forest[room];
            return room;
        };
        const auto include = [&](std::uint32_t a, std::uint32_t b) {
            const auto first = rootOf(a), second = rootOf(b);
            if (first == second) return false;
            forest[second] = first;
            const auto door = doorway(a, b);
            result.connections.push_back({a, b, door});
            result.cells[index(result.width, static_cast<std::uint32_t>(door.x),
                               static_cast<std::uint32_t>(door.y))] = 0;
            return true;
        };
        for (const auto& [a, b] : config.requiredConnections)
            (void)include(a, b);
        std::vector<std::pair<std::uint32_t, std::uint32_t>> candidates;
        for (std::uint32_t room = 0; room < roomCount; ++room) {
            const auto x = room % config.roomColumns;
            if (x + 1 < config.roomColumns
                && !blockedEdge(config, room, room + 1))
                candidates.emplace_back(room, room + 1);
            if (room + config.roomColumns < roomCount
                && !blockedEdge(config, room, room + config.roomColumns))
                candidates.emplace_back(room, room + config.roomColumns);
        }
        for (std::size_t i = candidates.size(); i > 1; --i)
            std::swap(candidates[i - 1], candidates[nextRandom(random) % i]);
        for (const auto& [a, b] : candidates)
            if (result.connections.size() + 1 < roomCount) (void)include(a, b);
        std::vector<std::uint8_t> reached(roomCount, 0);
        std::vector<std::uint32_t> frontier{startRoom};
        reached[startRoom] = 1;
        for (std::size_t head = 0; head < frontier.size(); ++head) {
            const auto from = frontier[head];
            for (const auto& edge : result.connections) {
                const auto to = edge.first == from ? edge.second
                    : edge.second == from ? edge.first : roomCount;
                if (to < roomCount && !reached[to]) {
                    reached[to] = 1;
                    parent[to] = static_cast<std::int32_t>(from);
                    frontier.push_back(to);
                }
            }
        }
    }
    std::vector<std::uint32_t> path;
    for (auto at = static_cast<std::int32_t>(exitRoom); at >= 0; at = parent[at]) {
        path.push_back(static_cast<std::uint32_t>(at));
        if (at == static_cast<std::int32_t>(startRoom)) break;
    }
    std::reverse(path.begin(), path.end());
    const auto roomAnchor = [&](std::uint32_t i, std::size_t role) -> TileCoord {
        return {result.rooms[i].origin.x + roleAnchors[i][role].x,
                result.rooms[i].origin.y + roleAnchors[i][role].y};
    };
    result.start = roomAnchor(startRoom, 0);
    result.exit = roomAnchor(exitRoom, 2);
    result.reward = roomAnchor(path[path.size() / 2], 1);
    for (const auto& edge : result.connections) {
        if ((edge.first == exitRoom && edge.second == static_cast<std::uint32_t>(parent[exitRoom]))
            || (edge.second == exitRoom && edge.first == static_cast<std::uint32_t>(parent[exitRoom]))) {
            result.gate = edge.doorway;
            break;
        }
    }
    result.cells[index(result.width, static_cast<std::uint32_t>(result.gate.x),
                       static_cast<std::uint32_t>(result.gate.y))] = 2;
    if (config.extraConnections) {
        // Classify the two sides of the gate in the original tree. A loop may
        // remain on either side, but must never bridge the locked cut.
        std::vector<std::uint8_t> exitSide(roomCount, 0);
        std::vector<std::uint32_t> frontier{exitRoom};
        exitSide[exitRoom] = 1;
        while (!frontier.empty()) {
            const auto current = frontier.back();
            frontier.pop_back();
            for (const auto& edge : result.connections) {
                if (edge.doorway.x == result.gate.x
                    && edge.doorway.y == result.gate.y) continue;
                const auto next = edge.first == current ? edge.second
                    : edge.second == current ? edge.first : roomCount;
                if (next < roomCount && !exitSide[next]) {
                    exitSide[next] = 1;
                    frontier.push_back(next);
                }
            }
        }
        std::vector<std::pair<std::uint32_t, std::uint32_t>> candidates;
        const auto isConnected = [&](std::uint32_t a, std::uint32_t b) {
            return std::any_of(result.connections.begin(), result.connections.end(),
                [&](const RoomConnection2D& edge) {
                    return (edge.first == a && edge.second == b)
                        || (edge.first == b && edge.second == a);
                });
        };
        for (std::uint32_t room = 0; room + 1 < roomCount; ++room) {
            const auto x = room % config.roomColumns;
            if (x + 1 < config.roomColumns
                && exitSide[room] == exitSide[room + 1]
                && !blockedEdge(config, room, room + 1)
                && !isConnected(room, room + 1))
                candidates.emplace_back(room, room + 1);
            if (room + config.roomColumns < roomCount
                && exitSide[room] == exitSide[room + config.roomColumns]
                && !blockedEdge(config, room, room + config.roomColumns)
                && !isConnected(room, room + config.roomColumns))
                candidates.emplace_back(room, room + config.roomColumns);
        }
        for (std::size_t i = candidates.size(); i > 1; --i)
            std::swap(candidates[i - 1], candidates[nextRandom(random) % i]);
        const auto count = std::min<std::size_t>(config.extraConnections,
                                                  candidates.size());
        for (std::size_t i = 0; i < count; ++i) {
            const auto [a, b] = candidates[i];
            const auto door = doorway(a, b);
            result.connections.push_back({a, b, door});
            result.cells[index(result.width, static_cast<std::uint32_t>(door.x),
                               static_cast<std::uint32_t>(door.y))] = 0;
        }
    }
    result.startId = result.generationId + "/start";
    result.rewardId = result.generationId + "/reward";
    result.gateId = result.generationId + "/gate";
    result.exitId = result.generationId + "/exit";
    if (!config.portalLinks.empty()) {
        std::map<std::string_view, const RoomMarker2D*, std::less<>> markerIndex;
        for (const auto& marker : result.markers)
            markerIndex.emplace(marker.persistentId, &marker);
        std::vector<std::uint8_t> gateSide(roomCount, 0);
        std::vector<std::uint32_t> frontier{exitRoom};
        gateSide[exitRoom] = 1;
        for (std::size_t head = 0; head < frontier.size(); ++head) {
            const auto from = frontier[head];
            for (const auto& edge : result.connections) {
                if (edge.doorway.x == result.gate.x
                    && edge.doorway.y == result.gate.y) continue;
                const auto to = edge.first == from ? edge.second
                    : edge.second == from ? edge.first : roomCount;
                if (to < roomCount && !gateSide[to]) {
                    gateSide[to] = 1;
                    frontier.push_back(to);
                }
            }
        }
        for (const auto& link : config.portalLinks) {
            const auto fromId = result.rooms[link.fromRoom].persistentId
                + "/marker/" + link.fromMarker;
            const auto toId = result.rooms[link.toRoom].persistentId
                + "/marker/" + link.toMarker;
            const auto from = markerIndex.find(fromId), to = markerIndex.find(toId);
            if (from == markerIndex.end() || to == markerIndex.end())
                return {};
            result.portalLinks.push_back({result.generationId + "/portal/" + link.id,
                link.fromRoom, link.toRoom, fromId, toId,
                from->second->cell, to->second->cell, link.bidirectional,
                gateSide[link.fromRoom] != gateSide[link.toRoom],
                link.clockwiseQuarterTurns});
        }
    }
    return result;
}

} // namespace

bool captureRoomTemplateFromTilemap2D(const Tilemap& source,
                                      std::uint32_t floorTileId,
                                      std::uint32_t wallTileId,
                                      RoomTemplate2D& inOut,
                                      std::string* error) {
    if (floorTileId == wallTileId || source.cols < 5 || source.cols > 15
        || source.rows < 5 || source.rows > 15) {
        if (error) *error = "invalid authored Tilemap dimensions or tile IDs";
        return false;
    }
    RoomTemplate2D draft = inOut;
    draft.width = source.cols;
    draft.height = source.rows;
    draft.cells.clear();
    draft.cells.reserve(static_cast<std::size_t>(source.cols) * source.rows);
    for (std::uint32_t y = 0; y < source.rows; ++y) {
        for (std::uint32_t x = 0; x < source.cols; ++x) {
            const auto tile = source.getTile(TileCoord{static_cast<std::int32_t>(x),
                                                        static_cast<std::int32_t>(y)});
            if (tile != floorTileId && tile != wallTileId) {
                if (error) *error = "authored room contains a third tile ID";
                return false;
            }
            draft.cells.push_back(tile == floorTileId ? 0 : 1);
        }
    }
    std::string detail;
    if (!validTemplate(draft, detail)) {
        if (error) *error = detail;
        return false;
    }
    inOut = std::move(draft);
    if (error) error->clear();
    return true;
}

bool validateRoomLevel2D(const RoomLevel2D& level, std::string* error) {
    const auto fail = [&](const char* reason) {
        if (error) *error = reason;
        return false;
    };
    if (level.version != 1 || level.width < 5 || level.width > 225
        || level.height < 5 || level.height > 225
        || level.cells.size() != static_cast<std::size_t>(level.width) * level.height
        || level.rooms.size() < 3 || level.rooms.size() > 256
        || level.connections.size() + 1 < level.rooms.size()
        || level.connections.size() > 480
        || level.generationId.empty() || level.startId.empty()
        || level.rewardId.empty() || level.gateId.empty() || level.exitId.empty()
        || level.floorTileId > 65535 || level.wallTileId > 65535
        || level.gateTileId > 65535
        || level.floorTileId == level.wallTileId
        || level.floorTileId == level.gateTileId
        || level.wallTileId == level.gateTileId
        || level.startId == level.rewardId || level.startId == level.gateId
        || level.startId == level.exitId || level.rewardId == level.gateId
        || level.rewardId == level.exitId || level.gateId == level.exitId)
        return fail("invalid level shape or identity");
    const auto in = [&](TileCoord p) {
        return p.x >= 0 && p.y >= 0 && p.x < static_cast<std::int32_t>(level.width)
            && p.y < static_cast<std::int32_t>(level.height);
    };
    const auto cell = [&](TileCoord p) {
        return level.cells[index(level.width, static_cast<std::uint32_t>(p.x),
                                  static_cast<std::uint32_t>(p.y))];
    };
    if (!in(level.start) || !in(level.reward) || !in(level.gate) || !in(level.exit)
        || cell(level.start) != 0 || cell(level.reward) != 0
        || cell(level.gate) != 2 || cell(level.exit) != 0
        || (level.start.x == level.reward.x && level.start.y == level.reward.y)
        || (level.reward.x == level.exit.x && level.reward.y == level.exit.y))
        return fail("invalid start, reward, gate or exit placement");
    std::uint32_t gateCount = 0;
    for (const auto c : level.cells) {
        if (c > 2) return fail("invalid tile kind");
        if (c == 2) ++gateCount;
    }
    if (gateCount != 1) return fail("level needs exactly one gate");
    std::int32_t maxGridX = -1, maxGridY = -1;
    for (std::size_t i = 0; i < level.rooms.size(); ++i) {
        const auto& room = level.rooms[i];
        if (room.templateId.empty() || room.persistentId.empty()
            || !in(room.origin) || room.grid.x < 0 || room.grid.y < 0)
            return fail("invalid room identity or origin");
        maxGridX = std::max(maxGridX, room.grid.x);
        maxGridY = std::max(maxGridY, room.grid.y);
        for (std::size_t j = 0; j < i; ++j) {
            const auto& prior = level.rooms[j];
            if (room.persistentId == prior.persistentId
                || (room.grid.x == prior.grid.x && room.grid.y == prior.grid.y)
                || (room.origin.x == prior.origin.x && room.origin.y == prior.origin.y))
                return fail("duplicate room identity or placement");
        }
    }
    const auto columns = static_cast<std::uint32_t>(maxGridX + 1);
    const auto rows = static_cast<std::uint32_t>(maxGridY + 1);
    if (columns == 0 || columns > 16 || rows == 0 || rows > 16
        || columns * rows != level.rooms.size()
        || (level.width - 1) % columns != 0
        || (level.height - 1) % rows != 0)
        return fail("room grid does not cover the level");
    if (level.connections.size()
        > (columns - 1) * rows + (rows - 1) * columns)
        return fail("too many room connections");
    const auto strideX = (level.width - 1) / columns;
    const auto strideY = (level.height - 1) / rows;
    if (strideX < 4 || strideX > 14 || strideY < 4 || strideY > 14)
        return fail("invalid room span");
    for (const auto& room : level.rooms)
        if (room.origin.x != room.grid.x * static_cast<std::int32_t>(strideX)
            || room.origin.y != room.grid.y * static_cast<std::int32_t>(strideY))
            return fail("room origin does not match its grid slot");
    if (level.markers.size() > level.rooms.size() * 32)
        return fail("generated room marker budget exceeded");
    std::set<std::string> markerIds;
    std::map<std::string_view, const RoomMarker2D*, std::less<>> markerIndex;
    std::set<std::pair<std::int32_t, std::int32_t>> markerCells;
    for (const auto& marker : level.markers) {
        if (marker.room >= level.rooms.size() || !validWorldId(marker.kind)
            || !validMarkerProperties(marker.properties)
            || !markerIds.insert(marker.persistentId).second
            || !markerCells.emplace(marker.cell.x, marker.cell.y).second
            || !in(marker.cell) || cell(marker.cell) != 0)
            return fail("invalid generated room marker");
        const auto& room = level.rooms[marker.room];
        const auto prefix = room.persistentId + "/marker/";
        if (!marker.persistentId.starts_with(prefix)
            || !validMarkerId(marker.persistentId.substr(prefix.size()))
            || marker.cell.x <= room.origin.x
            || marker.cell.y <= room.origin.y
            || marker.cell.x >= room.origin.x + static_cast<std::int32_t>(strideX)
            || marker.cell.y >= room.origin.y + static_cast<std::int32_t>(strideY)
            || (marker.cell.x == level.start.x && marker.cell.y == level.start.y)
            || (marker.cell.x == level.reward.x && marker.cell.y == level.reward.y)
            || (marker.cell.x == level.exit.x && marker.cell.y == level.exit.y))
            return fail("room marker overlaps boundary or reserved content");
        markerIndex.emplace(marker.persistentId, &marker);
    }
    std::vector<std::uint32_t> parent(level.rooms.size());
    for (std::uint32_t i = 0; i < parent.size(); ++i) parent[i] = i;
    const auto root = [&](std::uint32_t node) {
        while (parent[node] != node) node = parent[node];
        return node;
    };
    bool gateIsConnection = false;
    std::set<std::pair<std::uint32_t, std::uint32_t>> connectionPairs;
    std::set<std::pair<std::int32_t, std::int32_t>> doorways;
    for (const auto& edge : level.connections) {
        if (edge.first >= level.rooms.size() || edge.second >= level.rooms.size()
            || edge.first == edge.second || !in(edge.doorway)
            || cell(edge.doorway) == 1) return fail("invalid room connection");
        const auto& first = level.rooms[edge.first];
        const auto& second = level.rooms[edge.second];
        const auto dx = first.grid.x - second.grid.x;
        const auto dy = first.grid.y - second.grid.y;
        if ((dx != 0 && dy != 0) || (dx == 0 && dy == 0)
            || (dx < -1 || dx > 1 || dy < -1 || dy > 1))
            return fail("connection joins nonadjacent rooms");
        if (!connectionPairs.emplace(std::min(edge.first, edge.second),
                                     std::max(edge.first, edge.second)).second
            || !doorways.emplace(edge.doorway.x, edge.doorway.y).second)
            return fail("duplicate room connection or doorway");
        if ((dx != 0 && (edge.doorway.x != std::max(first.origin.x, second.origin.x)
                || edge.doorway.y <= first.origin.y
                || edge.doorway.y >= first.origin.y + static_cast<std::int32_t>(strideY)))
            || (dy != 0 && (edge.doorway.y != std::max(first.origin.y, second.origin.y)
                || edge.doorway.x <= first.origin.x
                || edge.doorway.x >= first.origin.x + static_cast<std::int32_t>(strideX))))
            return fail("connection doorway is outside shared boundary");
        const auto a = root(edge.first), b = root(edge.second);
        if (a != b) parent[a] = b;
        if (edge.doorway.x == level.gate.x && edge.doorway.y == level.gate.y)
            gateIsConnection = true;
    }
    for (std::uint32_t i = 1; i < parent.size(); ++i)
        if (root(i) != root(0)) return fail("room graph is disconnected");
    if (!gateIsConnection) return fail("gate must occupy a room connection");
    const auto slots = level.cells.size();
    std::vector<std::uint8_t> seen(slots * 2, 0);
    struct SearchState { TileCoord cell; bool reward; };
    std::queue<SearchState> frontier;
    frontier.push({level.start, false});
    seen[index(level.width, static_cast<std::uint32_t>(level.start.x),
               static_cast<std::uint32_t>(level.start.y)) * 2] = 1;
    bool reachedReward = false, reachedExitWithReward = false, reachedExitWithoutReward = false;
    constexpr std::array<TileCoord, 4> steps{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
    while (!frontier.empty()) {
        const auto state = frontier.front(); frontier.pop();
        if (state.cell.x == level.reward.x && state.cell.y == level.reward.y) reachedReward = true;
        if (state.cell.x == level.exit.x && state.cell.y == level.exit.y) {
            if (state.reward) reachedExitWithReward = true;
            else reachedExitWithoutReward = true;
        }
        for (const auto& step : steps) {
            TileCoord next{state.cell.x + step.x, state.cell.y + step.y};
            if (!in(next)) continue;
            const bool hasReward = state.reward
                || (next.x == level.reward.x && next.y == level.reward.y);
            const auto kind = cell(next);
            if (kind == 1 || (kind == 2 && !hasReward)) continue;
            const auto at = index(level.width, static_cast<std::uint32_t>(next.x),
                                  static_cast<std::uint32_t>(next.y)) * 2 + (hasReward ? 1u : 0u);
            if (!seen[at]) { seen[at] = 1; frontier.push({next, hasReward}); }
        }
    }
    if (!reachedReward || !reachedExitWithReward || reachedExitWithoutReward)
        return fail("reward-gated exit is unreachable or bypassable");
    // The gate itself must be the cut separating start from exit; collecting
    // the reward does not justify a route that walks around its closed tile.
    std::vector<std::uint8_t> withoutGate(slots, 0);
    std::queue<TileCoord> closedFrontier;
    closedFrontier.push(level.start);
    withoutGate[index(level.width, static_cast<std::uint32_t>(level.start.x),
                      static_cast<std::uint32_t>(level.start.y))] = 1;
    while (!closedFrontier.empty()) {
        const auto current = closedFrontier.front(); closedFrontier.pop();
        if (current.x == level.exit.x && current.y == level.exit.y)
            return fail("exit bypasses the locked gate");
        for (const auto& step : steps) {
            TileCoord next{current.x + step.x, current.y + step.y};
            if (!in(next) || cell(next) != 0) continue;
            const auto at = index(level.width, static_cast<std::uint32_t>(next.x),
                                  static_cast<std::uint32_t>(next.y));
            if (!withoutGate[at]) { withoutGate[at] = 1; closedFrontier.push(next); }
        }
    }
    if (level.portalLinks.size() > 64)
        return fail("generated room portal budget exceeded");
    std::string_view previousPortal;
    for (const auto& link : level.portalLinks) {
        const auto prefix = level.generationId + "/portal/";
        if (!link.persistentId.starts_with(prefix)
            || !validMarkerId(link.persistentId.substr(prefix.size()))
            || (!previousPortal.empty() && link.persistentId <= previousPortal)
            || link.fromRoom >= level.rooms.size()
            || link.toRoom >= level.rooms.size())
            return fail("invalid generated room portal identity");
        previousPortal = link.persistentId;
        const auto from = markerIndex.find(link.fromMarkerId);
        const auto to = markerIndex.find(link.toMarkerId);
        if (from == markerIndex.end() || to == markerIndex.end()
            || from->second->room != link.fromRoom
            || to->second->room != link.toRoom
            || from->second->cell.x != link.fromCell.x
            || from->second->cell.y != link.fromCell.y
            || to->second->cell.x != link.toCell.x
            || to->second->cell.y != link.toCell.y)
            return fail("room portal endpoints do not match markers");
        const auto fromReached = withoutGate[index(level.width,
            static_cast<std::uint32_t>(link.fromCell.x),
            static_cast<std::uint32_t>(link.fromCell.y))] != 0;
        const auto toReached = withoutGate[index(level.width,
            static_cast<std::uint32_t>(link.toCell.x),
            static_cast<std::uint32_t>(link.toCell.y))] != 0;
        if (link.clockwiseQuarterTurns > 3
            || link.requiresGateOpen != (fromReached != toReached))
            return fail("room portal gate requirement does not match layout");
    }
    if (error) error->clear();
    return true;
}

RoomLevel2D assembleRoomLevel2D(const RoomAssemblyConfig2D& config) {
    std::string diagnostic;
    if (validConfig(config, diagnostic)) {
        auto result = build(config);
        if (validateRoomLevel2D(result, &diagnostic)) return result;
    }
    RoomAssemblyConfig2D safe;
    safe.worldId = validWorldId(config.worldId) ? config.worldId : "fallback-world";
    safe.seed = config.seed;
    safe.roomColumns = 3;
    safe.roomRows = 1;
    safe.floorTileId = config.floorTileId;
    safe.wallTileId = config.wallTileId;
    safe.gateTileId = config.gateTileId;
    if (safe.floorTileId > 65535 || safe.wallTileId > 65535
        || safe.gateTileId > 65535 || safe.floorTileId == safe.wallTileId
        || safe.floorTileId == safe.gateTileId || safe.wallTileId == safe.gateTileId) {
        safe.floorTileId = 0; safe.wallTileId = 1; safe.gateTileId = 2;
    }
    safe.templates = {fallbackTemplate()};
    auto result = build(safe);
    result.usedFallback = true;
    result.diagnostic = diagnostic.empty() ? "authored generation failed" : diagnostic;
    return result;
}

bool validateRoomAssemblyConfig2D(const RoomAssemblyConfig2D& config,
                                  std::string* error) {
    std::string diagnostic;
    const bool valid = validConfig(config, diagnostic);
    if (error) *error = std::move(diagnostic);
    return valid;
}

RoomAssemblyAudit2D auditRoomAssemblySeeds2D(
    const RoomAssemblyConfig2D& config, std::span<const std::uint64_t> seeds) {
    RoomAssemblyAudit2D audit;
    if (!validConfig(config, audit.diagnostic)) return audit;
    if (seeds.empty() || seeds.size() > 256) {
        audit.diagnostic = "seed audit requires 1..256 explicit seeds";
        return audit;
    }
    std::set<std::uint64_t> uniqueSeeds(seeds.begin(), seeds.end());
    if (uniqueSeeds.size() != seeds.size()) {
        audit.diagnostic = "seed audit contains duplicate seeds";
        return audit;
    }
    audit.valid = true;
    audit.seeds.reserve(seeds.size());
    for (const auto seed : seeds) {
        auto input = config;
        input.seed = seed;
        const auto level = assembleRoomLevel2D(input);
        RoomAssemblySeedAudit2D sample;
        sample.seed = seed;
        sample.generationId = level.generationId;
        sample.templateCounts.assign(config.templates.size(), 0);
        sample.valid = !level.usedFallback;
        sample.diagnostic = level.diagnostic;
        if (sample.valid) sample.valid = validateRoomLevel2D(level, &sample.diagnostic);
        if (sample.valid) {
            for (const auto& room : level.rooms) {
                const auto found = std::find_if(config.templates.begin(), config.templates.end(),
                    [&](const RoomTemplate2D& candidate) {
                        return candidate.id == room.templateId;
                    });
                if (found == config.templates.end()) {
                    sample.valid = false;
                    sample.diagnostic = "generated room refers to an unknown template";
                    break;
                }
                ++sample.templateCounts[static_cast<std::size_t>(found - config.templates.begin())];
            }
        }
        if (!sample.valid) {
            audit.valid = false;
            if (audit.diagnostic.empty())
                audit.diagnostic = "one or more authored seeds failed preflight";
        }
        audit.seeds.push_back(std::move(sample));
    }
    return audit;
}

bool restoreRoomLevel2D(const RoomAssemblyConfig2D& config,
                        std::string_view savedGenerationId,
                        RoomLevel2D& out, std::string* error) {
    if (savedGenerationId.empty()) {
        if (error) *error = "saved generation identity is empty";
        return false;
    }
    auto rebuilt = assembleRoomLevel2D(config);
    if (rebuilt.generationId != savedGenerationId) {
        if (error) *error = "saved generation identity differs from current content";
        return false;
    }
    out = std::move(rebuilt);
    if (error) error->clear();
    return true;
}

bool validateRoomMarkerState2D(const RoomLevel2D& level,
                               const RoomMarkerState2D& state) {
    if (level.usedFallback || !validateRoomLevel2D(level)
        || state.generationId != level.generationId) return false;
    std::set<std::string_view> known;
    for (const auto& marker : level.markers) known.insert(marker.persistentId);
    std::string_view previous;
    for (const auto& id : state.removedMarkerIds) {
        if (id.empty() || (!previous.empty() && id <= previous)
            || !known.contains(id)) return false;
        previous = id;
    }
    return true;
}

bool removeRoomMarker2D(const RoomLevel2D& level,
                        std::string_view markerId,
                        RoomMarkerState2D& state) {
    if (markerId.empty() || !validateRoomMarkerState2D(level, state))
        return false;
    const auto found = std::find_if(level.markers.begin(), level.markers.end(),
        [&](const RoomMarker2D& marker) {
            return marker.persistentId == markerId;
        });
    if (found == level.markers.end()) return false;
    const auto position = std::lower_bound(state.removedMarkerIds.begin(),
        state.removedMarkerIds.end(), markerId);
    if (position != state.removedMarkerIds.end() && *position == markerId)
        return true;
    state.removedMarkerIds.insert(position, found->persistentId);
    return true;
}

bool planRoomMarkerActivation2D(
    const RoomLevel2D& level, const RoomMarkerState2D& state,
    std::span<const std::uint32_t> activeRooms,
    std::span<const std::string> publishedMarkerIds,
    RoomMarkerActivationPlan2D& out) {
    if (!validateRoomMarkerState2D(level, state)) return false;
    std::uint32_t previousRoom = 0;
    bool firstRoom = true;
    for (const auto room : activeRooms) {
        if (room >= level.rooms.size() || (!firstRoom && room <= previousRoom))
            return false;
        previousRoom = room;
        firstRoom = false;
    }
    std::map<std::string, const RoomMarker2D*, std::less<>> known;
    for (const auto& marker : level.markers)
        known.emplace(marker.persistentId, &marker);
    std::string_view previousId;
    for (const auto& id : publishedMarkerIds) {
        if (id.empty() || (!previousId.empty() && id <= previousId)
            || !known.contains(id)) return false;
        previousId = id;
    }
    RoomMarkerActivationPlan2D candidate;
    for (const auto& [id, marker] : known) {
        if (std::binary_search(activeRooms.begin(), activeRooms.end(),
                marker->room)
            && !std::binary_search(state.removedMarkerIds.begin(),
                state.removedMarkerIds.end(), id))
            candidate.desiredMarkerIds.push_back(id);
    }
    for (const auto& id : candidate.desiredMarkerIds) {
        if (!std::binary_search(publishedMarkerIds.begin(),
                publishedMarkerIds.end(), id))
            candidate.create.push_back(*known.at(id));
    }
    for (const auto& id : publishedMarkerIds) {
        if (!std::binary_search(candidate.desiredMarkerIds.begin(),
                candidate.desiredMarkerIds.end(), id))
            candidate.retireMarkerIds.push_back(id);
    }
    out = std::move(candidate);
    return true;
}

bool resolveRoomPortal2D(const RoomLevel2D& level,
                         std::string_view portalId,
                         std::string_view enteredMarkerId,
                         bool gateOpen, RoomPortalTransition2D& out) {
    if (portalId.empty() || enteredMarkerId.empty() || level.usedFallback)
        return false;
    const auto link = std::find_if(level.portalLinks.begin(),
        level.portalLinks.end(), [&](const RoomPortalLink2D& candidate) {
            return candidate.persistentId == portalId;
        });
    if (link == level.portalLinks.end()
        || (link->requiresGateOpen && !gateOpen)) return false;
    RoomPortalTransition2D candidate;
    candidate.portalId = link->persistentId;
    if (enteredMarkerId == link->fromMarkerId) {
        candidate.sourceMarkerId = link->fromMarkerId;
        candidate.destinationMarkerId = link->toMarkerId;
        candidate.sourceRoom = link->fromRoom;
        candidate.destinationRoom = link->toRoom;
        candidate.sourceCell = link->fromCell;
        candidate.destinationCell = link->toCell;
        candidate.clockwiseQuarterTurns = link->clockwiseQuarterTurns;
    } else if (link->bidirectional && enteredMarkerId == link->toMarkerId) {
        candidate.sourceMarkerId = link->toMarkerId;
        candidate.destinationMarkerId = link->fromMarkerId;
        candidate.sourceRoom = link->toRoom;
        candidate.destinationRoom = link->fromRoom;
        candidate.sourceCell = link->toCell;
        candidate.destinationCell = link->fromCell;
        candidate.clockwiseQuarterTurns =
            (4 - link->clockwiseQuarterTurns) % 4;
    } else {
        return false;
    }
    out = std::move(candidate);
    return true;
}

bool resolveActiveRoomPortal2D(const RoomLevel2D& level,
                               const RoomMarkerState2D& markerState,
                               std::string_view portalId,
                               std::string_view enteredMarkerId,
                               bool gateOpen,
                               RoomPortalTransition2D& out) {
    if (level.generationId.empty()
        || markerState.generationId != level.generationId) return false;
    RoomPortalTransition2D candidate;
    if (!resolveRoomPortal2D(level, portalId, enteredMarkerId,
                             gateOpen, candidate)) return false;
    const auto removed = [&](const std::string& id) {
        return std::find(markerState.removedMarkerIds.begin(),
            markerState.removedMarkerIds.end(), id)
            != markerState.removedMarkerIds.end();
    };
    if (removed(candidate.sourceMarkerId)
        || removed(candidate.destinationMarkerId)) return false;
    out = std::move(candidate);
    return true;
}

bool listActiveRoomPortals2D(const RoomLevel2D& level,
                             const RoomMarkerState2D& markerState,
                             std::uint32_t sourceRoom, bool gateOpen,
                             std::vector<RoomPortalTransition2D>& out) {
    if (level.usedFallback || sourceRoom >= level.rooms.size()
        || level.generationId.empty()
        || markerState.generationId != level.generationId) return false;
    std::vector<RoomPortalTransition2D> candidate;
    candidate.reserve(level.portalLinks.size() * 2);
    for (const auto& link : level.portalLinks) {
        if (link.fromRoom == sourceRoom) {
            RoomPortalTransition2D transition;
            if (resolveActiveRoomPortal2D(level, markerState,
                    link.persistentId, link.fromMarkerId, gateOpen,
                    transition)) candidate.push_back(std::move(transition));
        }
        if (link.bidirectional && link.toRoom == sourceRoom
            && link.toMarkerId != link.fromMarkerId) {
            RoomPortalTransition2D transition;
            if (resolveActiveRoomPortal2D(level, markerState,
                    link.persistentId, link.toMarkerId, gateOpen,
                    transition)) candidate.push_back(std::move(transition));
        }
    }
    out = std::move(candidate);
    return true;
}

bool listNearbyRoomPortals2D(const RoomLevel2D& level,
                             const RoomMarkerState2D& markerState,
                             std::uint32_t sourceRoom, bool gateOpen,
                             RoomPortalPoint2D observer, float cellWidth,
                             float cellHeight, float maxRenderDistance,
                             std::vector<RoomPortalTransition2D>& out) {
    if (!std::isfinite(observer.x) || !std::isfinite(observer.y)
        || !std::isfinite(cellWidth) || !std::isfinite(cellHeight)
        || cellWidth <= 0.0f || cellHeight <= 0.0f
        || !std::isfinite(maxRenderDistance) || maxRenderDistance < 0.0f)
        return false;
    std::vector<RoomPortalTransition2D> active;
    if (!listActiveRoomPortals2D(level, markerState, sourceRoom,
                                  gateOpen, active)) return false;
    std::vector<RoomPortalTransition2D> candidate;
    candidate.reserve(active.size());
    const double limitSquared = static_cast<double>(maxRenderDistance)
        * maxRenderDistance;
    for (auto& portal : active) {
        const double centerX = (static_cast<double>(portal.sourceCell.x) + 0.5)
            * cellWidth;
        const double centerY = (static_cast<double>(portal.sourceCell.y) + 0.5)
            * cellHeight;
        const double dx = centerX - observer.x;
        const double dy = centerY - observer.y;
        if (dx * dx + dy * dy <= limitSquared)
            candidate.push_back(std::move(portal));
    }
    out = std::move(candidate);
    return true;
}

bool makeRoomPortalTransform2D(const RoomPortalTransition2D& transition,
                               float cellWidth, float cellHeight,
                               RoomPortalTransform2D& out) {
    if (transition.portalId.empty() || transition.sourceMarkerId.empty()
        || transition.destinationMarkerId.empty()
        || transition.sourceCell.x < 0 || transition.sourceCell.y < 0
        || transition.destinationCell.x < 0 || transition.destinationCell.y < 0
        || !std::isfinite(cellWidth) || !std::isfinite(cellHeight)
        || cellWidth <= 0.0f || cellHeight <= 0.0f
        || transition.clockwiseQuarterTurns > 3) return false;
    RoomPortalTransform2D candidate;
    switch (transition.clockwiseQuarterTurns) {
    case 1: candidate.m00 = 0.0f; candidate.m01 = -1.0f;
            candidate.m10 = 1.0f; candidate.m11 = 0.0f; break;
    case 2: candidate.m00 = -1.0f; candidate.m11 = -1.0f; break;
    case 3: candidate.m00 = 0.0f; candidate.m01 = 1.0f;
            candidate.m10 = -1.0f; candidate.m11 = 0.0f; break;
    default: break;
    }
    const double sx = (static_cast<double>(transition.sourceCell.x) + 0.5)
        * cellWidth;
    const double sy = (static_cast<double>(transition.sourceCell.y) + 0.5)
        * cellHeight;
    const double dx = (static_cast<double>(transition.destinationCell.x) + 0.5)
        * cellWidth;
    const double dy = (static_cast<double>(transition.destinationCell.y) + 0.5)
        * cellHeight;
    candidate.tx = static_cast<float>(dx - candidate.m00 * sx - candidate.m01 * sy);
    candidate.ty = static_cast<float>(dy - candidate.m10 * sx - candidate.m11 * sy);
    if (!std::isfinite(candidate.tx) || !std::isfinite(candidate.ty))
        return false;
    out = candidate;
    return true;
}

bool mapRoomPortalPoint2D(const RoomPortalTransform2D& transform,
                          RoomPortalPoint2D point, RoomPortalPoint2D& out) {
    if (!std::isfinite(point.x) || !std::isfinite(point.y)
        || !std::isfinite(transform.m00) || !std::isfinite(transform.m01)
        || !std::isfinite(transform.m10) || !std::isfinite(transform.m11)
        || !std::isfinite(transform.tx) || !std::isfinite(transform.ty))
        return false;
    const RoomPortalPoint2D candidate{
        static_cast<float>(static_cast<double>(transform.m00) * point.x
            + static_cast<double>(transform.m01) * point.y + transform.tx),
        static_cast<float>(static_cast<double>(transform.m10) * point.x
            + static_cast<double>(transform.m11) * point.y + transform.ty)};
    if (!std::isfinite(candidate.x) || !std::isfinite(candidate.y))
        return false;
    out = candidate;
    return true;
}

bool mapRoomPortalVector2D(const RoomPortalTransform2D& transform,
                           RoomPortalPoint2D vector, RoomPortalPoint2D& out) {
    if (!std::isfinite(vector.x) || !std::isfinite(vector.y)
        || !std::isfinite(transform.m00) || !std::isfinite(transform.m01)
        || !std::isfinite(transform.m10) || !std::isfinite(transform.m11))
        return false;
    const RoomPortalPoint2D candidate{
        static_cast<float>(static_cast<double>(transform.m00) * vector.x
            + static_cast<double>(transform.m01) * vector.y),
        static_cast<float>(static_cast<double>(transform.m10) * vector.x
            + static_cast<double>(transform.m11) * vector.y)};
    if (!std::isfinite(candidate.x) || !std::isfinite(candidate.y))
        return false;
    out = candidate;
    return true;
}

bool prepareRoomPortalStep2D(const RoomLevel2D& level,
                             const RoomMarkerState2D& markerState,
                             std::string_view portalId,
                             std::string_view enteredMarkerId, bool gateOpen,
                             float cellWidth, float cellHeight,
                             bool destinationResident,
                             std::uint64_t destinationContentVersion,
                             RoomPortalStep2D& out) {
    if (!destinationResident || !destinationContentVersion) return false;
    RoomPortalStep2D candidate;
    if (!resolveActiveRoomPortal2D(level, markerState, portalId,
            enteredMarkerId, gateOpen, candidate.transition)
        || !makeRoomPortalTransform2D(candidate.transition,
            cellWidth, cellHeight, candidate.transform)) return false;
    candidate.generationId = level.generationId;
    candidate.destinationContentVersion = destinationContentVersion;
    out = std::move(candidate);
    return true;
}

bool validateRoomPortalStep2D(const RoomLevel2D& level,
                              const RoomMarkerState2D& markerState,
                              bool gateOpen, bool destinationResident,
                              std::uint64_t destinationContentVersion,
                              const RoomPortalStep2D& step) {
    if (!destinationResident || !destinationContentVersion
        || step.destinationContentVersion != destinationContentVersion
        || step.generationId != level.generationId) return false;
    RoomPortalTransition2D current;
    if (!resolveActiveRoomPortal2D(level, markerState,
            step.transition.portalId, step.transition.sourceMarkerId,
            gateOpen, current)) return false;
    return current.portalId == step.transition.portalId
        && current.sourceMarkerId == step.transition.sourceMarkerId
        && current.destinationMarkerId == step.transition.destinationMarkerId
        && current.sourceRoom == step.transition.sourceRoom
        && current.destinationRoom == step.transition.destinationRoom
        && current.sourceCell.x == step.transition.sourceCell.x
        && current.sourceCell.y == step.transition.sourceCell.y
        && current.destinationCell.x == step.transition.destinationCell.x
        && current.destinationCell.y == step.transition.destinationCell.y
        && current.clockwiseQuarterTurns
            == step.transition.clockwiseQuarterTurns;
}

bool projectRoomPortalPose2D(const RoomPortalStep2D& step,
                             RoomPortalPoint2D position,
                             RoomPortalPoint2D direction,
                             RoomPortalPose2D& out) {
    if (step.generationId.empty() || !step.destinationContentVersion)
        return false;
    RoomPortalPose2D candidate;
    if (!mapRoomPortalPoint2D(step.transform, position, candidate.position)
        || !mapRoomPortalVector2D(step.transform, direction,
            candidate.direction)) return false;
    candidate.room = step.transition.destinationRoom;
    candidate.contentVersion = step.destinationContentVersion;
    out = candidate;
    return true;
}

bool projectRoomPortalView2D(const RoomPortalStep2D& step,
                             RoomPortalPoint2D observer,
                             RoomPortalPoint2D cameraPosition,
                             RoomPortalPoint2D cameraDirection,
                             float cellWidth, float cellHeight,
                             float maxRenderDistance,
                             RoomPortalView2D& out) {
    if (!std::isfinite(observer.x) || !std::isfinite(observer.y)
        || !std::isfinite(cellWidth) || !std::isfinite(cellHeight)
        || cellWidth <= 0.0f || cellHeight <= 0.0f
        || !std::isfinite(maxRenderDistance) || maxRenderDistance < 0.0f)
        return false;
    const double x = (static_cast<double>(step.transition.sourceCell.x) + 0.5)
        * cellWidth;
    const double y = (static_cast<double>(step.transition.sourceCell.y) + 0.5)
        * cellHeight;
    const double dx = x - observer.x;
    const double dy = y - observer.y;
    const double limit = static_cast<double>(maxRenderDistance)
        * maxRenderDistance;
    if (dx * dx + dy * dy > limit) return false;
    RoomPortalView2D candidate;
    if (!projectRoomPortalPose2D(step, cameraPosition, cameraDirection,
            candidate.camera)) return false;
    candidate.apertureMin = {
        static_cast<float>(static_cast<double>(step.transition.sourceCell.x)
            * cellWidth),
        static_cast<float>(static_cast<double>(step.transition.sourceCell.y)
            * cellHeight)};
    candidate.apertureMax = {candidate.apertureMin.x + cellWidth,
        candidate.apertureMin.y + cellHeight};
    if (!std::isfinite(candidate.apertureMin.x)
        || !std::isfinite(candidate.apertureMin.y)
        || !std::isfinite(candidate.apertureMax.x)
        || !std::isfinite(candidate.apertureMax.y)) return false;
    out = candidate;
    return true;
}

bool raycastRoomPortal2D(const RoomLevel2D& level,
                         const RoomMarkerState2D& markerState,
                         bool gateOpen, bool destinationResident,
                         std::uint64_t destinationContentVersion,
                         const RoomPortalStep2D& step,
                         const ITileCollisionQuery& destinationQuery,
                         RoomPortalPoint2D origin,
                         RoomPortalPoint2D direction, float maxDistance,
                         CollisionFlags mask, RoomPortalRaycast2D& out) {
    if (!validateRoomPortalStep2D(level, markerState, gateOpen,
            destinationResident, destinationContentVersion, step)
        || !std::isfinite(maxDistance) || maxDistance < 0.0f
        || (direction.x == 0.0f && direction.y == 0.0f)) return false;
    RoomPortalRaycast2D candidate;
    if (!projectRoomPortalPose2D(step, origin, direction, candidate.ray))
        return false;
    candidate.portalId = step.transition.portalId;
    const Ray2D ray{{candidate.ray.position.x, candidate.ray.position.y},
                    {candidate.ray.direction.x, candidate.ray.direction.y}, 0.0f};
    candidate.hit = destinationQuery.raycast(ray, maxDistance, mask);
    out = std::move(candidate);
    return true;
}

bool applyRoomLevelToTilemap2D(const RoomLevel2D& level, Tilemap& map,
                                std::uint32_t tileWidth, std::uint32_t tileHeight) {
    if (tileWidth == 0 || tileHeight == 0 || tileWidth > 4096
        || tileHeight > 4096 || !validateRoomLevel2D(level)) return false;
    try {
        std::vector<std::uint16_t> dense;
        dense.reserve(level.cells.size());
        for (const auto cell : level.cells) {
            dense.push_back(static_cast<std::uint16_t>(cell == 0 ? level.floorTileId
                : cell == 1 ? level.wallTileId : level.gateTileId));
        }
        std::unordered_map<std::uint32_t, CollisionFlags> flags;
        flags.emplace(level.floorTileId, CollisionFlags::Empty);
        flags.emplace(level.wallTileId, CollisionFlags::Solid);
        flags.emplace(level.gateTileId, CollisionFlags::Solid);
        map.tileIds16.swap(dense);
        map.tileIds32.clear();
        map.tileCollisionFlags.swap(flags);
        map.cols = level.width;
        map.rows = level.height;
        map.tileWidth = tileWidth;
        map.tileHeight = tileHeight;
        map.defaultTileId = level.wallTileId;
        map.mode = TileIdPackMode::Narrow16;
        map.loadState = TileLoadState::Loaded;
        map.counters.tiles_resident.store(level.cells.size(), std::memory_order_relaxed);
        map.counters.tiles_mutated.fetch_add(1, std::memory_order_relaxed);
        return true;
    } catch (...) {
        return false;
    }
}

bool editRoomTile2D(const RoomLevel2D& level, Tilemap& map,
                    TileCoord cell, std::uint32_t tileId, TileRect& dirty)
{
    if (level.generationId.empty() || map.cols != level.width
        || map.rows != level.height || map.mode != TileIdPackMode::Narrow16
        || map.tileIds16.size() != level.cells.size()
        || !map.isInRange(cell)
        || (tileId != level.floorTileId && tileId != level.wallTileId
            && tileId != level.gateTileId)) return false;
    if (map.getTile(cell) == tileId) {
        dirty = {};
        return true;
    }
    map.setTile(cell, tileId);
    if (map.getTile(cell) != tileId) return false;
    dirty = {cell.x, cell.y, cell.x + 1, cell.y + 1};
    return true;
}

TileEditStatus2D editRoomTileWithJournal2D(
    const RoomLevel2D& level, TileEditJournal2D& journal,
    TileEditToken2D token, TileCoord cell, std::uint32_t expectedTileId,
    std::uint32_t replacementTileId, TileRect& dirty) {
    const auto accepted = [&](std::uint32_t id) {
        return id == level.floorTileId || id == level.wallTileId
            || id == level.gateTileId;
    };
    if (level.generationId.empty() || journal.cols() != level.width
        || journal.rows() != level.height || cell.x < 0 || cell.y < 0
        || cell.x >= static_cast<std::int32_t>(level.width)
        || cell.y >= static_cast<std::int32_t>(level.height)
        || !accepted(expectedTileId) || !accepted(replacementTileId))
        return TileEditStatus2D::Invalid;
    const auto status = journal.apply(token,
        {{{cell.x, cell.y}, expectedTileId, replacementTileId}});
    if (status != TileEditStatus2D::Ok) return status;
    dirty = expectedTileId == replacementTileId
        ? TileRect{} : TileRect{cell.x, cell.y, cell.x + 1, cell.y + 1};
    return TileEditStatus2D::Ok;
}

} // namespace ayt::ay2d

#include <AY2DEditor/RoomAssemblyDocument2D.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ayt::ay2d::editor {
namespace {

using Json = nlohmann::json;

Json parseRecipeJson(const std::string& text) {
    std::vector<std::unordered_set<std::string>> objectKeys;
    return Json::parse(text, [&](int, Json::parse_event_t event, Json& value) {
        switch (event) {
        case Json::parse_event_t::object_start:
            objectKeys.emplace_back();
            break;
        case Json::parse_event_t::key: {
            const auto& key = value.get_ref<const std::string&>();
            if (!objectKeys.back().insert(key).second)
                throw std::runtime_error("duplicate field: " + key);
            break;
        }
        case Json::parse_event_t::object_end:
            objectKeys.pop_back();
            break;
        default:
            break;
        }
        return true;
    });
}

void knownKeys(const Json& object, std::initializer_list<std::string_view> keys) {
    if (!object.is_object()) throw std::runtime_error("expected JSON object");
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (std::find(keys.begin(), keys.end(), it.key()) == keys.end())
            throw std::runtime_error("unknown field: " + it.key());
    }
}

std::uint32_t smallUnsigned(const Json& value) {
    if (!value.is_number_unsigned()) throw std::runtime_error("expected unsigned integer");
    const auto number = value.get<std::uint64_t>();
    if (number > UINT32_MAX) throw std::runtime_error("integer exceeds 32 bits");
    return static_cast<std::uint32_t>(number);
}

std::uint64_t decimalSeed(const Json& value) {
    if (!value.is_string()) throw std::runtime_error("seed must be decimal string");
    const auto& digits = value.get_ref<const std::string&>();
    if (digits.empty() || digits.size() > 20)
        throw std::runtime_error("invalid seed");
    std::uint64_t seed = 0;
    const auto [end, error] = std::from_chars(digits.data(),
                                             digits.data() + digits.size(), seed);
    if (error != std::errc{} || end != digits.data() + digits.size())
        throw std::runtime_error("invalid seed");
    return seed;
}

TileCoord cell(const Json& value) {
    if (!value.is_array() || value.size() != 2)
        throw std::runtime_error("cell must have two coordinates");
    const auto x = smallUnsigned(value.at(0));
    const auto y = smallUnsigned(value.at(1));
    if (x > 15 || y > 15) throw std::runtime_error("cell outside room bounds");
    return {static_cast<std::int32_t>(x), static_cast<std::int32_t>(y)};
}

RoomTemplate2D parseTemplate(const Json& value) {
    knownKeys(value, {"id", "rows", "northCol", "eastRow", "southCol",
                      "westRow", "markers", "selectionWeight", "minInstances",
                      "maxInstances", "startCell", "rewardCell", "exitCell"});
    RoomTemplate2D room;
    room.id = value.at("id").get<std::string>();
    const auto& rows = value.at("rows");
    if (!rows.is_array() || rows.size() < 5 || rows.size() > 15)
        throw std::runtime_error("room needs 5..15 rows");
    room.height = static_cast<std::uint32_t>(rows.size());
    for (const auto& rowValue : rows) {
        const auto row = rowValue.get<std::string>();
        if (room.width == 0) room.width = static_cast<std::uint32_t>(row.size());
        if (row.size() != room.width || room.width < 5 || room.width > 15)
            throw std::runtime_error("room rows need equal width of 5..15");
        for (const char c : row) {
            if (c != '.' && c != '#')
                throw std::runtime_error("room row uses only '.' and '#'");
            room.cells.push_back(c == '#' ? 1 : 0);
        }
    }
    room.northCol = smallUnsigned(value.at("northCol"));
    room.eastRow = smallUnsigned(value.at("eastRow"));
    room.southCol = smallUnsigned(value.at("southCol"));
    room.westRow = smallUnsigned(value.at("westRow"));
    if (value.contains("startCell")) room.startCell = cell(value.at("startCell"));
    if (value.contains("rewardCell")) room.rewardCell = cell(value.at("rewardCell"));
    if (value.contains("exitCell")) room.exitCell = cell(value.at("exitCell"));
    if (value.contains("selectionWeight"))
        room.selectionWeight = smallUnsigned(value.at("selectionWeight"));
    if (value.contains("minInstances"))
        room.minInstances = smallUnsigned(value.at("minInstances"));
    if (value.contains("maxInstances"))
        room.maxInstances = smallUnsigned(value.at("maxInstances"));
    if (value.contains("markers")) {
        const auto& markers = value.at("markers");
        if (!markers.is_array() || markers.size() > 32)
            throw std::runtime_error("invalid markers array");
        for (const auto& item : markers) {
            knownKeys(item, {"id", "kind", "cell", "properties"});
            RoomMarkerTemplate2D marker{
                item.at("id").get<std::string>(),
                item.at("kind").get<std::string>(),
                cell(item.at("cell"))};
            if (item.contains("properties"))
                marker.properties = item.at("properties")
                    .get<std::map<std::string, std::string>>();
            room.markers.push_back(std::move(marker));
        }
    }
    return room;
}

Json templateJson(const RoomTemplate2D& room) {
    Json result = {
        {"id", room.id}, {"rows", Json::array()},
        {"northCol", room.northCol}, {"eastRow", room.eastRow},
        {"southCol", room.southCol}, {"westRow", room.westRow},
        {"selectionWeight", room.selectionWeight},
        {"minInstances", room.minInstances}, {"maxInstances", room.maxInstances},
        {"markers", Json::array()}};
    for (std::uint32_t y = 0; y < room.height; ++y) {
        std::string row;
        row.reserve(room.width);
        for (std::uint32_t x = 0; x < room.width; ++x)
            row.push_back(room.cells[static_cast<std::size_t>(y) * room.width + x]
                ? '#' : '.');
        result["rows"].push_back(std::move(row));
    }
    for (const auto& marker : room.markers) {
        Json markerJson = {
            {"id", marker.id}, {"kind", marker.kind},
            {"cell", Json::array({marker.cell.x, marker.cell.y})}};
        if (!marker.properties.empty()) markerJson["properties"] = marker.properties;
        result["markers"].push_back(std::move(markerJson));
    }
    if (room.startCell)
        result["startCell"] = Json::array({room.startCell->x, room.startCell->y});
    if (room.rewardCell)
        result["rewardCell"] = Json::array({room.rewardCell->x, room.rewardCell->y});
    if (room.exitCell)
        result["exitCell"] = Json::array({room.exitCell->x, room.exitCell->y});
    return result;
}

} // namespace

bool loadRoomAssemblyDocument2D(const std::string& json,
                                RoomAssemblyConfig2D& config,
                                std::string& error) {
    try {
        if (json.size() > 4 * 1024 * 1024)
            throw std::runtime_error("document exceeds 4 MiB");
        const auto root = parseRecipeJson(json);
        knownKeys(root, {"schemaVersion", "worldId", "version", "seed",
                         "roomColumns", "roomRows", "floorTileId", "wallTileId",
                         "gateTileId", "templates", "fixedTemplates",
                         "extraConnections", "blockedConnections",
                         "requiredConnections", "startRoom", "exitRoom",
                         "portalLinks"});
        if (smallUnsigned(root.at("schemaVersion")) != 1)
            throw std::runtime_error("unsupported schema version");
        RoomAssemblyConfig2D parsed;
        parsed.worldId = root.at("worldId").get<std::string>();
        parsed.version = smallUnsigned(root.at("version"));
        parsed.seed = decimalSeed(root.at("seed"));
        parsed.roomColumns = smallUnsigned(root.at("roomColumns"));
        parsed.roomRows = smallUnsigned(root.at("roomRows"));
        if (root.contains("startRoom"))
            parsed.startRoom = smallUnsigned(root.at("startRoom"));
        if (root.contains("exitRoom"))
            parsed.exitRoom = smallUnsigned(root.at("exitRoom"));
        parsed.floorTileId = smallUnsigned(root.at("floorTileId"));
        parsed.wallTileId = smallUnsigned(root.at("wallTileId"));
        parsed.gateTileId = smallUnsigned(root.at("gateTileId"));
        if (root.contains("extraConnections"))
            parsed.extraConnections = smallUnsigned(root.at("extraConnections"));
        const auto& templates = root.at("templates");
        if (!templates.is_array() || templates.empty() || templates.size() > 16)
            throw std::runtime_error("invalid templates array");
        for (const auto& item : templates)
            parsed.templates.push_back(parseTemplate(item));
        if (root.contains("fixedTemplates")) {
            const auto& fixed = root.at("fixedTemplates");
            if (!fixed.is_array() || fixed.size() > 256)
                throw std::runtime_error("invalid fixedTemplates array");
            for (const auto& item : fixed) {
                knownKeys(item, {"room", "templateId"});
                const auto slot = smallUnsigned(item.at("room"));
                const auto templateId = item.at("templateId").get<std::string>();
                if (!parsed.fixedTemplates.emplace(slot, templateId).second)
                    throw std::runtime_error("duplicate fixed room slot");
            }
        }
        if (root.contains("portalLinks")) {
            const auto& portals = root.at("portalLinks");
            if (!portals.is_array() || portals.size() > 64)
                throw std::runtime_error("invalid portalLinks array");
            for (const auto& item : portals) {
                knownKeys(item, {"id", "fromRoom", "fromMarker",
                                 "toRoom", "toMarker", "bidirectional",
                                 "clockwiseQuarterTurns"});
                parsed.portalLinks.push_back({
                    item.at("id").get<std::string>(),
                    smallUnsigned(item.at("fromRoom")),
                    smallUnsigned(item.at("toRoom")),
                    item.at("fromMarker").get<std::string>(),
                    item.at("toMarker").get<std::string>(),
                    item.value("bidirectional", true),
                    item.contains("clockwiseQuarterTurns")
                        ? smallUnsigned(item.at("clockwiseQuarterTurns")) : 0});
            }
        }
        if (root.contains("blockedConnections")) {
            const auto& blocked = root.at("blockedConnections");
            if (!blocked.is_array() || blocked.size() > 480)
                throw std::runtime_error("invalid blockedConnections array");
            for (const auto& edge : blocked) {
                if (!edge.is_array() || edge.size() != 2)
                    throw std::runtime_error("blocked connection needs two room slots");
                parsed.blockedConnections.emplace_back(
                    smallUnsigned(edge.at(0)), smallUnsigned(edge.at(1)));
            }
        }
        if (root.contains("requiredConnections")) {
            const auto& required = root.at("requiredConnections");
            if (!required.is_array() || required.size() > 255)
                throw std::runtime_error("invalid requiredConnections array");
            for (const auto& edge : required) {
                if (!edge.is_array() || edge.size() != 2)
                    throw std::runtime_error("required connection needs two room slots");
                parsed.requiredConnections.emplace_back(
                    smallUnsigned(edge.at(0)), smallUnsigned(edge.at(1)));
            }
        }
        if (!validateRoomAssemblyConfig2D(parsed, &error)) return false;
        config = std::move(parsed);
        error.clear();
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool saveRoomAssemblyDocument2D(const RoomAssemblyConfig2D& config,
                                std::string& json, std::string& error) {
    if (!validateRoomAssemblyConfig2D(config, &error)) return false;
    try {
        Json root = {
            {"schemaVersion", 1}, {"worldId", config.worldId},
            {"version", config.version}, {"seed", std::to_string(config.seed)},
            {"roomColumns", config.roomColumns}, {"roomRows", config.roomRows},
            {"floorTileId", config.floorTileId},
            {"wallTileId", config.wallTileId}, {"gateTileId", config.gateTileId},
            {"extraConnections", config.extraConnections},
            {"templates", Json::array()}, {"fixedTemplates", Json::array()},
            {"blockedConnections", Json::array()},
            {"requiredConnections", Json::array()}};
        if (config.startRoom) root["startRoom"] = *config.startRoom;
        if (config.exitRoom) root["exitRoom"] = *config.exitRoom;
        for (const auto& room : config.templates)
            root["templates"].push_back(templateJson(room));
        for (const auto& [slot, templateId] : config.fixedTemplates)
            root["fixedTemplates"].push_back({
                {"room", slot}, {"templateId", templateId}});
        if (!config.portalLinks.empty()) {
            root["portalLinks"] = Json::array();
            for (const auto& link : config.portalLinks) {
                Json item = {{"id", link.id}, {"fromRoom", link.fromRoom},
                    {"fromMarker", link.fromMarker}, {"toRoom", link.toRoom},
                    {"toMarker", link.toMarker}};
                if (!link.bidirectional) item["bidirectional"] = false;
                if (link.clockwiseQuarterTurns != 0)
                    item["clockwiseQuarterTurns"] = link.clockwiseQuarterTurns;
                root["portalLinks"].push_back(std::move(item));
            }
        }
        for (const auto& [a, b] : config.blockedConnections)
            root["blockedConnections"].push_back(Json::array({a, b}));
        for (const auto& [a, b] : config.requiredConnections)
            root["requiredConnections"].push_back(Json::array({a, b}));
        auto encoded = root.dump(2);
        if (encoded.size() > 4 * 1024 * 1024)
            throw std::runtime_error("document exceeds 4 MiB");
        json = std::move(encoded);
        error.clear();
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool loadRoomMarkerStateDocument2D(const RoomLevel2D& level,
                                   const std::string& json,
                                   RoomMarkerState2D& state,
                                   std::string& error) {
    if (json.size() > 4 * 1024 * 1024) {
        error = "room marker state exceeds 4 MiB";
        return false;
    }
    try {
        const auto root = Json::parse(json);
        knownKeys(root, {"schemaVersion", "generationId", "removedMarkerIds"});
        if (smallUnsigned(root.at("schemaVersion")) != 1)
            throw std::runtime_error("unsupported room marker state version");
        RoomMarkerState2D candidate;
        candidate.generationId = root.at("generationId").get<std::string>();
        const auto& ids = root.at("removedMarkerIds");
        if (!ids.is_array() || ids.size() > 8192)
            throw std::runtime_error("invalid removed marker list");
        candidate.removedMarkerIds = ids.get<std::vector<std::string>>();
        if (!validateRoomMarkerState2D(level, candidate))
            throw std::runtime_error("room marker state does not match generation");
        state = std::move(candidate);
        error.clear();
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool saveRoomMarkerStateDocument2D(const RoomLevel2D& level,
                                   const RoomMarkerState2D& state,
                                   std::string& json,
                                   std::string& error) {
    if (!validateRoomMarkerState2D(level, state)) {
        error = "room marker state does not match generation";
        return false;
    }
    try {
        const Json root = {
            {"schemaVersion", 1}, {"generationId", state.generationId},
            {"removedMarkerIds", state.removedMarkerIds}};
        auto encoded = root.dump(2);
        if (encoded.size() > 4 * 1024 * 1024)
            throw std::runtime_error("room marker state exceeds 4 MiB");
        json = std::move(encoded);
        error.clear();
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

} // namespace ayt::ay2d::editor

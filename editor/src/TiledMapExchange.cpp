#include <AY2DEditor/TiledMapExchange.h>

#include <nlohmann/json.hpp>
#include <pugixml.hpp>
#include <zlib.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ayt::ay2d::editor {
namespace {

using Json = nlohmann::json;

// Tiled keeps bit 29 after orientation changes, even for orthogonal maps.
constexpr uint32_t kTiledTransformMask = 0xf0000000u;
constexpr uint32_t kTiledGidMask = ~kTiledTransformMask;
constexpr uintmax_t kMaxExchangeBytes = 64u * 1024u * 1024u;

void setError(std::string* error, const std::string& text)
{
    if (error != nullptr) *error = text;
}

bool readText(const std::filesystem::path& path, std::string& text,
              std::string* error)
{
    std::error_code fileError;
    const uintmax_t size = std::filesystem::file_size(path, fileError);
    if (fileError || size > kMaxExchangeBytes) {
        setError(error, "Tiled file is missing or exceeds 64 MiB: "
            + path.string());
        return false;
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        setError(error, "Could not open Tiled file: " + path.string());
        return false;
    }
    text.assign(static_cast<size_t>(size), '\0');
    if (!text.empty()
        && !input.read(text.data(), static_cast<std::streamsize>(text.size()))) {
        setError(error, "Could not read Tiled file: " + path.string());
        return false;
    }
    return true;
}

bool readJson(const std::filesystem::path& path, Json& root,
              std::string* error)
{
    std::string text;
    if (!readText(path, text, error)) return false;
    try {
        root = Json::parse(text);
        if (!root.is_object()) {
            setError(error, "Tiled JSON root must be an object: "
                + path.string());
            return false;
        }
        return true;
    } catch (const std::exception& exception) {
        setError(error, "Invalid Tiled JSON in " + path.string()
            + ": " + exception.what());
        return false;
    }
}

struct TilesetData {
    std::string name;
    std::string image;
    uint32_t imageWidth = 0u;
    uint32_t imageHeight = 0u;
    uint32_t tileWidth = 0u;
    uint32_t tileHeight = 0u;
    uint32_t tileCount = 0u;
    uint32_t columns = 0u;
    uint32_t margin = 0u;
    uint32_t spacing = 0u;
    bool hasWangSets = false;
    Json tiles = Json::array();
};

bool parseTsx(const std::filesystem::path& path, TilesetData& result,
              TiledMapExchangeReport* /*report*/, std::string* error)
{
    std::string text;
    if (!readText(path, text, error)) return false;
    pugi::xml_document xml;
    const pugi::xml_parse_result parsed = xml.load_buffer(
        text.data(), text.size(), pugi::parse_default);
    if (!parsed) {
        setError(error, "Invalid external TSX XML: " + path.string());
        return false;
    }
    const pugi::xml_node tileset = xml.child("tileset");
    const pugi::xml_node image = tileset.child("image");
    if (!tileset) {
        setError(error, "External TSX must contain a tileset: "
            + path.string());
        return false;
    }
    auto uintAttribute = [](pugi::xml_node node, const char* name)
        -> std::optional<uint32_t> {
        const std::string_view value = node.attribute(name).value();
        uint32_t parsedValue = 0u;
        const auto [end, ec] = std::from_chars(
            value.data(), value.data() + value.size(), parsedValue);
        if (ec == std::errc{} && end == value.data() + value.size())
            return parsedValue;
        return std::nullopt;
    };
    result.name = tileset.attribute("name")
        ? tileset.attribute("name").value() : path.stem().string();
    result.tileWidth = uintAttribute(tileset, "tilewidth").value_or(0u);
    result.tileHeight = uintAttribute(tileset, "tileheight").value_or(0u);
    result.tileCount = uintAttribute(tileset, "tilecount").value_or(0u);
    result.columns = uintAttribute(tileset, "columns").value_or(0u);
    result.margin = uintAttribute(tileset, "margin").value_or(0u);
    result.spacing = uintAttribute(tileset, "spacing").value_or(0u);
    result.hasWangSets = static_cast<bool>(tileset.child("wangsets"));
    result.image = image.attribute("source").value();
    result.imageWidth = uintAttribute(image, "width").value_or(0u);
    result.imageHeight = uintAttribute(image, "height").value_or(0u);
    result.tiles = Json::array();
    for (const pugi::xml_node tile : tileset.children("tile")) {
        const auto tileId = uintAttribute(tile, "id");
        if (!tileId) {
            setError(error, "External TSX contains a tile without a valid ID.");
            return false;
        }
        Json definition = {{"id", *tileId}};
        const pugi::xml_node tileImage = tile.child("image");
        if (tileImage) {
            definition["image"] = tileImage.attribute("source").value();
            definition["imagewidth"] = uintAttribute(tileImage, "width").value_or(0u);
            definition["imageheight"] = uintAttribute(tileImage, "height").value_or(0u);
            for (const char* field : {"x", "y", "width", "height"}) {
                if (tile.attribute(field)) {
                    const auto value = uintAttribute(tile, field);
                    if (!value) {
                        setError(error, "External TSX contains an invalid tile image region.");
                        return false;
                    }
                    definition[field] = *value;
                }
            }
        }
        if (tile.attribute("class")) definition["class"] = tile.attribute("class").value();
        if (tile.attribute("type")) definition["type"] = tile.attribute("type").value();
        Json properties = Json::array();
        for (const pugi::xml_node property : tile.child("properties").children("property")) {
            const std::string name = property.attribute("name").value();
            const std::string value = property.attribute("value")
                ? property.attribute("value").value() : property.child_value();
            properties.push_back({{"name", name}, {"value", value}});
        }
        if (!properties.empty()) definition["properties"] = std::move(properties);
        if (tile.child("objectgroup")) definition["objectgroup"] = Json::object();
        Json frames = Json::array();
        for (const pugi::xml_node frame : tile.child("animation").children("frame")) {
            const auto frameId = uintAttribute(frame, "tileid");
            const auto duration = uintAttribute(frame, "duration");
            if (!frameId || !duration || *duration == 0u) {
                setError(error, "External TSX contains an invalid animation frame.");
                return false;
            }
            frames.push_back({{"tileid", *frameId}, {"duration", *duration}});
        }
        if (!frames.empty()) definition["animation"] = std::move(frames);
        result.tiles.push_back(std::move(definition));
    }
    if (result.image.empty() && result.tiles.empty()) {
        setError(error, "External TSX has neither an atlas image nor collection tiles.");
        return false;
    }
    return true;
}

bool parseTilesetJson(const Json& root, const std::filesystem::path& owner,
                      TilesetData& result, std::string* error)
{
    if (!root.is_object() || (!root.contains("image")
                              && !root.contains("tiles"))) {
        setError(error, "Tiled tileset has neither an atlas image nor collection tiles.");
        return false;
    }
    result.name = root.value("name", owner.stem().string());
    result.image = root.value("image", std::string{});
    result.imageWidth = root.value("imagewidth", 0u);
    result.imageHeight = root.value("imageheight", 0u);
    result.tileWidth = root.value("tilewidth", 0u);
    result.tileHeight = root.value("tileheight", 0u);
    result.tileCount = root.value("tilecount", 0u);
    result.columns = root.value("columns", 0u);
    result.margin = root.value("margin", 0u);
    result.spacing = root.value("spacing", 0u);
    result.hasWangSets = root.contains("wangsets")
        && !root.at("wangsets").empty();
    result.tiles = root.value("tiles", Json::array());
    return true;
}

bool loadTileset(const Json& entry, const std::filesystem::path& mapPath,
                 TilesetData& result, TiledMapExchangeReport* report,
                 std::string* error)
{
    std::filesystem::path source = mapPath;
    if (!entry.contains("source")) {
        if (!parseTilesetJson(entry, mapPath, result, error)) return false;
    } else {
        source = mapPath.parent_path()
            / std::filesystem::u8path(entry.at("source").get<std::string>());
        std::string extension = source.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char ch) { return static_cast<char>(
                           std::tolower(ch)); });
        if (extension == ".tsx") {
            if (!parseTsx(source, result, report, error)) return false;
        } else {
            Json root;
            if (!readJson(source, root, error)
                || !parseTilesetJson(root, source, result, error)) return false;
        }
    }
    auto resolveImage = [&](const std::string& pathText) {
        std::filesystem::path image = std::filesystem::u8path(pathText);
        if (image.is_relative()) image = source.parent_path() / image;
        return std::filesystem::absolute(image).lexically_normal().string();
    };
    if (!result.image.empty()) result.image = resolveImage(result.image);
    if (result.tiles.is_array()) {
        for (Json& tile : result.tiles) {
            if (tile.is_object() && tile.contains("image")
                && tile.at("image").is_string()
                && !tile.at("image").get<std::string>().empty()) {
                tile["image"] = resolveImage(tile.at("image").get<std::string>());
            }
        }
    }
    return true;
}

std::optional<uint32_t> propertyUInt(const Json& properties,
                                     const std::string& name)
{
    if (!properties.is_array()) return std::nullopt;
    for (const auto& property : properties) {
        if (!property.is_object() || property.value("name", std::string{})
            != name || !property.contains("value")) continue;
        try {
            if (property.at("value").is_number_unsigned()) {
                return property.at("value").get<uint32_t>();
            }
            if (property.at("value").is_number_integer()) {
                const int64_t value = property.at("value").get<int64_t>();
                if (value >= 0 && value <= (std::numeric_limits<uint32_t>::max)()) {
                    return static_cast<uint32_t>(value);
                }
            }
            if (property.at("value").is_string()) {
                const unsigned long long value = std::stoull(
                    property.at("value").get<std::string>());
                if (value <= (std::numeric_limits<uint32_t>::max)()) {
                    return static_cast<uint32_t>(value);
                }
            }
        } catch (...) {
        }
    }
    return std::nullopt;
}

void appendWarning(TiledMapExchangeReport* report, const std::string& text)
{
    if (report == nullptr) return;
    if (std::find(report->warnings.begin(), report->warnings.end(), text)
        == report->warnings.end()) {
        report->warnings.push_back(text);
    }
}

bool stringProperty(const Json& properties, std::string_view name,
                    std::optional<std::string>& result, std::string* error)
{
    result.reset();
    if (!properties.is_array()) {
        setError(error, "Tiled properties must be an array.");
        return false;
    }
    for (const Json& property : properties) {
        if (!property.is_object()
            || property.value("name", std::string{}) != name) continue;
        if (result || !property.contains("value")
            || !property.at("value").is_string()) {
            setError(error, "AY Tiled editor metadata property is duplicated or not a string.");
            return false;
        }
        result = property.at("value").get<std::string>();
    }
    return true;
}

using TerrainTileIndex = std::unordered_map<uint32_t,
    std::unordered_set<uint32_t>>;

TerrainTileIndex indexTerrainTiles(
    const std::map<uint32_t, TerrainDefinition>& terrains)
{
    TerrainTileIndex index;
    for (const auto& [terrainId, terrain] : terrains) {
        auto& tiles = index[terrainId];
        tiles.insert(terrain.fallbackTileId);
        for (const AutoTileRule& rule : terrain.rules) {
            tiles.insert(rule.tileId);
        }
    }
    return index;
}

bool importEditorMetadata(const Json& properties,
                          TilemapDocument::Snapshot& snapshot,
                          std::string* error)
{
    std::optional<std::string> encoded;
    if (!stringProperty(properties, "ayEditorMetadata", encoded, error))
        return false;
    if (!encoded) return true;
    const Json metadata = Json::parse(*encoded);
    const uint32_t metadataVersion = metadata.is_object()
        ? metadata.value("version", 0u) : 0u;
    if ((metadataVersion != 1u && metadataVersion != 2u
         && metadataVersion != 3u)
        || !metadata.contains("terrains") || !metadata.at("terrains").is_array()
        || !metadata.contains("stamps") || !metadata.at("stamps").is_array()) {
        setError(error, "AY Tiled editor metadata has an unsupported version or shape.");
        return false;
    }
    const Json& terrains = metadata.at("terrains");
    const Json& stamps = metadata.at("stamps");
    if (terrains.size() > TilemapDocument::kMaxTileAssets
        || stamps.size() > TilemapDocument::kMaxTileStamps) {
        setError(error, "AY Tiled editor metadata exceeds the authoring budget.");
        return false;
    }
    size_t totalRules = 0u;
    for (const Json& source : terrains) {
        if (!source.is_object() || !source.contains("rules")
            || !source.at("rules").is_array()) {
            setError(error, "AY Tiled terrain definition is malformed.");
            return false;
        }
        TerrainDefinition terrain;
        terrain.terrainId = source.value("terrainId", 0u);
        terrain.name = source.value("name", std::string{});
        terrain.fallbackTileId = source.value("fallbackTileId", 0u);
        if (terrain.terrainId == 0u || terrain.name.empty()
            || (terrain.fallbackTileId != 0u
                && !snapshot.tileAssets.contains(terrain.fallbackTileId))) {
            setError(error, "AY Tiled terrain has an invalid ID, name or tile reference.");
            return false;
        }
        totalRules += source.at("rules").size();
        if (totalRules > TilemapDocument::kMaxTileAssets) {
            setError(error, "AY Tiled terrain rules exceed the authoring budget.");
            return false;
        }
        std::set<std::pair<uint8_t, uint8_t>> patterns;
        for (const Json& item : source.at("rules")) {
            const uint32_t match = item.value("matchMask", 256u);
            const uint32_t neighbors = item.value("neighborMask", 256u);
            const uint32_t tile = item.value("tileId", 0u);
            if (match > 255u || neighbors > 255u
                || (neighbors & ~match) != 0u
                || (tile != 0u && !snapshot.tileAssets.contains(tile))
                || !patterns.emplace(static_cast<uint8_t>(match),
                                     static_cast<uint8_t>(neighbors)).second) {
                setError(error, "AY Tiled terrain rule is invalid or duplicated.");
                return false;
            }
            terrain.rules.push_back({static_cast<uint8_t>(match),
                                     static_cast<uint8_t>(neighbors), tile});
        }
        if (!snapshot.terrains.emplace(terrain.terrainId,
                                       std::move(terrain)).second) {
            setError(error, "AY Tiled terrain IDs are duplicated.");
            return false;
        }
    }
    for (const Json& source : stamps) {
        if (!source.is_object() || !source.contains("cells")
            || !source.at("cells").is_array()
            || source.at("cells").empty()
            || source.at("cells").size() > TilemapDocument::kMaxStampCells) {
            setError(error, "AY Tiled Stamp is empty or malformed.");
            return false;
        }
        TileStampDefinition stamp;
        stamp.stampId = source.value("stampId", 0u);
        stamp.name = source.value("name", std::string{});
        if (stamp.stampId == 0u || stamp.name.empty()) {
            setError(error, "AY Tiled Stamp has an invalid ID or name.");
            return false;
        }
        std::set<std::pair<int32_t, int32_t>> offsets;
        for (const Json& item : source.at("cells")) {
            TileStampCell cell;
            cell.offsetCol = item.value("offsetCol", 0);
            cell.offsetRow = item.value("offsetRow", 0);
            cell.tileId = item.value("tileId", 0u);
            cell.terrainId = item.value("terrainId", 0u);
            const uint32_t shadowMask = item.value("shadowMask", 0u);
            if (cell.offsetCol < -TilemapDocument::kMaxStampOffset
                || cell.offsetCol > TilemapDocument::kMaxStampOffset
                || cell.offsetRow < -TilemapDocument::kMaxStampOffset
                || cell.offsetRow > TilemapDocument::kMaxStampOffset
                || (cell.tileId != snapshot.defaultTileId
                    && !snapshot.tileAssets.contains(cell.tileId))
                || (cell.terrainId != 0u
                    && (metadataVersion == 1u
                        || !snapshot.terrains.contains(cell.terrainId)))
                || (item.contains("shadowMask") && metadataVersion < 3u)
                || shadowMask > ShadowMask_All
                || !offsets.emplace(cell.offsetCol, cell.offsetRow).second) {
                setError(error, "AY Tiled Stamp has an invalid cell or tile reference.");
                return false;
            }
            if (item.contains("shadowMask")) {
                cell.shadowMask = static_cast<uint8_t>(shadowMask);
            }
            stamp.cells.push_back(cell);
        }
        if (!snapshot.tileStamps.emplace(stamp.stampId,
                                          std::move(stamp)).second) {
            setError(error, "AY Tiled Stamp IDs are duplicated.");
            return false;
        }
    }
    return true;
}

uint32_t allocateImplicitTileId(uint32_t gid, std::set<uint32_t>& reserved,
                                uint32_t& nextFreshTileId)
{
    if (reserved.insert(gid).second) return gid;
    while (!reserved.insert(nextFreshTileId).second) ++nextFreshTileId;
    return nextFreshTileId++;
}

bool importCollectionTileset(
    const TilesetData& tileset, uint32_t firstGid,
    TilemapDocument::Snapshot& snapshot,
    std::unordered_map<uint32_t, uint32_t>& gidToTile,
    std::set<uint32_t>& reservedIds, uint32_t& nextFreshTileId,
    uint32_t& nextAtlasId,
    std::string* error)
{
    if (tileset.tileWidth == 0u || tileset.tileHeight == 0u
        || !tileset.tiles.is_array() || tileset.tiles.empty()
        || tileset.tiles.size() > TilemapDocument::kMaxTileAssets
            - snapshot.tileAssets.size()) {
        setError(error, "A Tiled image collection exceeds the tile budget or has no tiles.");
        return false;
    }
    const std::string collectionName = tileset.name.empty()
        ? "Collection" : tileset.name;
    const std::string folder = "Tiles/" + collectionName;
    snapshot.assetFolders.push_back(folder);
    std::map<std::string, uint32_t> imageAtlases;
    std::unordered_map<uint32_t, uint32_t> localToInternal;
    for (const Json& definition : tileset.tiles) {
        if (!definition.is_object()) {
            setError(error, "A Tiled collection tile definition is invalid.");
            return false;
        }
        const uint32_t localId = definition.value("id", UINT32_MAX);
        const uint64_t gid64 = static_cast<uint64_t>(firstGid) + localId;
        const std::string image = definition.value("image", std::string{});
        const uint32_t imageWidth = definition.value("imagewidth", 0u);
        const uint32_t imageHeight = definition.value("imageheight", 0u);
        const uint32_t x = definition.value("x", 0u);
        const uint32_t y = definition.value("y", 0u);
        const uint32_t width = definition.value("width", imageWidth);
        const uint32_t height = definition.value("height", imageHeight);
        if (localId == UINT32_MAX || gid64 > kTiledGidMask
            || image.empty() || imageWidth == 0u || imageHeight == 0u
            || width == 0u || height == 0u
            || static_cast<uint64_t>(x) + width > imageWidth
            || static_cast<uint64_t>(y) + height > imageHeight
            || localToInternal.contains(localId)) {
            setError(error, "A Tiled collection tile has an invalid ID, image, or region.");
            return false;
        }
        const uint32_t gid = static_cast<uint32_t>(gid64);
        const auto explicitId = propertyUInt(definition.value("properties", Json::array()),
                                              "ayTileId");
        const uint32_t tileId = explicitId ? *explicitId
            : allocateImplicitTileId(gid, reservedIds, nextFreshTileId);
        if (!gidToTile.emplace(gid, tileId).second) {
            setError(error, "Tiled tileset GID ranges overlap.");
            return false;
        }
        uint32_t imageAtlasId = 0u;
        const auto existing = imageAtlases.find(image);
        if (existing != imageAtlases.end()) {
            imageAtlasId = existing->second;
            const TileAtlasSource& atlas = snapshot.tileAtlases.at(imageAtlasId);
            if (atlas.imageWidth != imageWidth
                || atlas.imageHeight != imageHeight) {
                setError(error, "A Tiled collection image has conflicting dimensions.");
                return false;
            }
        } else {
            if (snapshot.tileAtlases.size()
                >= TilemapDocument::kMaxAtlasSources) {
                setError(error, "A Tiled image collection exceeds the atlas budget.");
                return false;
            }
            TileAtlasSource atlas;
            atlas.atlasId = nextAtlasId++;
            atlas.name = collectionName + " "
                + std::filesystem::u8path(image).filename().string();
            atlas.sourcePath = image;
            atlas.imageWidth = imageWidth;
            atlas.imageHeight = imageHeight;
            atlas.layout = TileAtlasLayout::Regions;
            imageAtlasId = atlas.atlasId;
            snapshot.tileAtlases.emplace(imageAtlasId, std::move(atlas));
            imageAtlases.emplace(image, imageAtlasId);
        }
        TileAssetEntry asset;
        asset.tileId = tileId;
        asset.name = definition.value("class", definition.value("type",
            collectionName + " " + std::to_string(localId)));
        asset.folder = folder;
        asset.atlasId = imageAtlasId;
        asset.sourceX = x;
        asset.sourceY = y;
        asset.sourceWidth = width;
        asset.sourceHeight = height;
        snapshot.tileAssets.emplace(tileId, std::move(asset));
        localToInternal.emplace(localId, tileId);
        const Json properties = definition.value("properties", Json::array());
        if (const auto flags = propertyUInt(properties, "ayCollisionFlags")) {
            snapshot.collisionFlags[tileId] = *flags;
        } else if (definition.contains("objectgroup")) {
            snapshot.collisionFlags[tileId] = 1u;
        }
    }
    for (const Json& definition : tileset.tiles) {
        if (!definition.contains("animation")) continue;
        const uint32_t localId = definition.at("id").get<uint32_t>();
        const Json& animation = definition.at("animation");
        if (!animation.is_array()) {
            setError(error, "A Tiled collection animation is not an array.");
            return false;
        }
        std::vector<TileAnimationFrame> frames;
        for (const Json& frame : animation) {
            const uint32_t frameLocal = frame.value("tileid", UINT32_MAX);
            const uint32_t duration = frame.value("duration", 0u);
            const auto found = localToInternal.find(frameLocal);
            if (found == localToInternal.end() || duration == 0u) {
                setError(error, "A Tiled collection animation references an invalid tile or duration.");
                return false;
            }
            frames.push_back({found->second, duration});
        }
        if (!frames.empty()) {
            snapshot.animations[localToInternal.at(localId)] = std::move(frames);
        }
    }
    return true;
}

bool decodeBase64(std::string_view source, std::vector<uint8_t>& bytes)
{
    std::string compact;
    compact.reserve(source.size());
    for (const unsigned char ch : source) {
        if (std::isspace(ch)) continue;
        compact.push_back(static_cast<char>(ch));
    }
    if (compact.empty() || compact.size() % 4u != 0u) return false;
    bytes.clear();
    bytes.reserve(compact.size() / 4u * 3u);
    auto digit = [](char ch) -> int {
        if (ch >= 'A' && ch <= 'Z') return ch - 'A';
        if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
        if (ch >= '0' && ch <= '9') return ch - '0' + 52;
        if (ch == '+') return 62;
        if (ch == '/') return 63;
        return -1;
    };
    for (size_t i = 0u; i < compact.size(); i += 4u) {
        const int a = digit(compact[i]);
        const int b = digit(compact[i + 1u]);
        const bool pad2 = compact[i + 2u] == '=';
        const bool pad3 = compact[i + 3u] == '=';
        const int c = pad2 ? 0 : digit(compact[i + 2u]);
        const int d = pad3 ? 0 : digit(compact[i + 3u]);
        if (a < 0 || b < 0 || c < 0 || d < 0 || (pad2 && !pad3)
            || ((pad2 || pad3) && i + 4u != compact.size())
            || (pad2 && (b & 15) != 0) || (pad3 && !pad2 && (c & 3) != 0)) {
            return false;
        }
        bytes.push_back(static_cast<uint8_t>((a << 2) | (b >> 4)));
        if (!pad2) bytes.push_back(static_cast<uint8_t>((b << 4) | (c >> 2)));
        if (!pad3) bytes.push_back(static_cast<uint8_t>((c << 6) | d));
    }
    return true;
}

bool decodeCsv(std::string_view source, size_t expected,
               std::vector<uint32_t>& gids)
{
    gids.clear();
    size_t position = 0u;
    while (position < source.size()) {
        while (position < source.size()
               && std::isspace(static_cast<unsigned char>(source[position]))) ++position;
        if (position == source.size()) break;
        const char* begin = source.data() + position;
        const char* end = source.data() + source.size();
        uint32_t gid = 0u;
        const auto [after, ec] = std::from_chars(begin, end, gid);
        if (ec != std::errc{} || after == begin || gids.size() >= expected) return false;
        gids.push_back(gid);
        position = static_cast<size_t>(after - source.data());
        while (position < source.size()
               && std::isspace(static_cast<unsigned char>(source[position]))) ++position;
        if (position == source.size()) break;
        if (source[position] != ',') return false;
        ++position;
    }
    return gids.size() == expected;
}

bool decodeGids(const Json& data, std::string_view encoding,
                std::string_view compression, size_t expected,
                std::vector<uint32_t>& gids, std::string* error)
{
    const auto reject = [error](const char* message) {
        setError(error, message);
        return false;
    };
    if (expected == 0u || expected > TilemapDocument::kMaxMapCells) {
        return reject("Tiled tile layer dimensions exceed the editor budget.");
    }
    if (data.is_array()) {
        if ((!encoding.empty() && encoding != "csv")
            || !compression.empty() || data.size() != expected)
            return reject("Tiled array layer has an invalid cell count or encoding.");
        gids.clear();
        gids.reserve(expected);
        for (const auto& value : data) {
            if (!value.is_number_integer() && !value.is_number_unsigned())
                return reject("Tiled GID must be an unsigned 32-bit integer.");
            if ((value.is_number_integer() && value.get<int64_t>() < 0)
                || value.get<uint64_t>() > UINT32_MAX) {
                return reject("Tiled GID is outside the uint32 range.");
            }
            gids.push_back(value.get<uint32_t>());
        }
        return true;
    }
    if (!data.is_string()) return reject("Encoded Tiled layer data must be text.");
    const std::string source = data.get<std::string>();
    if (encoding == "csv") {
        if (!compression.empty()) return reject("CSV Tiled layers cannot be compressed.");
        if (!decodeCsv(source, expected, gids))
            return reject("Tiled CSV layer has malformed data or a wrong cell count.");
        return true;
    }
    if (encoding != "base64") return reject("Unsupported Tiled layer encoding.");
    std::vector<uint8_t> bytes;
    if (!decodeBase64(source, bytes)) return reject("Invalid Tiled Base64 layer data.");
    const size_t expectedBytes = expected * sizeof(uint32_t);
    if (!compression.empty()) {
        if (compression != "zlib" && compression != "gzip")
            return reject("Unsupported Tiled layer compression.");
        std::vector<uint8_t> expanded(expectedBytes);
        z_stream stream{};
        stream.next_in = bytes.data();
        stream.avail_in = static_cast<uInt>(bytes.size());
        stream.next_out = expanded.data();
        stream.avail_out = static_cast<uInt>(expanded.size());
        if (inflateInit2(&stream, compression == "gzip" ? MAX_WBITS + 16 : MAX_WBITS)
            != Z_OK) return reject("Could not initialize Tiled decompression.");
        const int status = inflate(&stream, Z_FINISH);
        const bool valid = status == Z_STREAM_END
            && stream.total_out == expectedBytes && stream.avail_in == 0u;
        inflateEnd(&stream);
        if (!valid) return reject("Tiled compressed layer is corrupt or has a wrong cell count.");
        bytes = std::move(expanded);
    }
    if (bytes.size() != expectedBytes)
        return reject("Tiled Base64 layer has a wrong cell count.");
    gids.resize(expected);
    for (size_t i = 0u; i < expected; ++i) {
        const size_t offset = i * 4u;
        gids[i] = uint32_t(bytes[offset])
            | (uint32_t(bytes[offset + 1u]) << 8u)
            | (uint32_t(bytes[offset + 2u]) << 16u)
            | (uint32_t(bytes[offset + 3u]) << 24u);
    }
    return true;
}

std::string relativeImagePath(const TilemapDocument& document,
                              const TileAtlasSource& atlas,
                              const std::filesystem::path& mapPath)
{
    std::filesystem::path source = std::filesystem::u8path(atlas.sourcePath);
    if (source.is_relative() && !document.path().empty()) {
        source = std::filesystem::u8path(document.path()).parent_path() / source;
    }
    if (!source.is_absolute()) return source.generic_string();
    std::error_code error;
    const std::filesystem::path relative = std::filesystem::relative(
        source, mapPath.parent_path(), error);
    // Windows cannot express a path relative to another drive. Some STL
    // implementations report an empty path with no error in that case.
    return error || relative.empty()
        ? source.generic_string() : relative.generic_string();
}

} // namespace

static bool importTiledMapRoot(const Json& root,
                               const std::filesystem::path& mapPath,
                               TilemapDocument& destination,
                               TiledMapExchangeReport* report,
                               std::string* error)
{
    try {
        if (root.value("orientation", std::string("orthogonal"))
            != "orthogonal") {
            setError(error, "Only orthogonal Tiled maps are supported.");
            return false;
        }
        uint32_t cols = root.value("width", 0u);
        uint32_t rows = root.value("height", 0u);
        const uint32_t tileWidth = root.value("tilewidth", 0u);
        const uint32_t tileHeight = root.value("tileheight", 0u);

        std::vector<Json> tileLayers;
        std::function<void(const Json&, bool, const std::string&)> visitLayers;
        visitLayers = [&](const Json& layers, bool parentVisible,
                          const std::string& prefix) {
            if (!layers.is_array()) return;
            for (const auto& layer : layers) {
                const std::string type = layer.value("type", std::string{});
                const bool visible = parentVisible && layer.value("visible", true);
                if (type == "group" || type == "tilelayer") {
                    if (layer.value("offsetx", 0.0) != 0.0
                        || layer.value("offsety", 0.0) != 0.0) {
                        appendWarning(report, "AY Tilemap imports Tiled layers with zero pixel offsets.");
                    }
                    if (layer.value("opacity", 1.0) != 1.0) {
                        appendWarning(report, "AY Tilemap imports Tiled layers at full opacity.");
                    }
                }
                if (type == "group") {
                    const std::string groupName = layer.value(
                        "name", std::string("Group"));
                    visitLayers(layer.value("layers", Json::array()), visible,
                                prefix + groupName + "/");
                } else if (type == "tilelayer") {
                    Json copy = layer;
                    copy["visible"] = visible;
                    copy["name"] = prefix + layer.value(
                        "name", std::string("Layer"));
                    tileLayers.push_back(std::move(copy));
                } else {
                    appendWarning(report, "Non-tile Tiled layers were skipped.");
                }
            }
        };
        visitLayers(root.value("layers", Json::array()), true, std::string{});
        if (tileLayers.empty()) {
            setError(error, "The Tiled map contains no tile layers.");
            return false;
        }

        for (const auto& layer : tileLayers) {
            for (const auto& chunk : layer.value("chunks", Json::array())) {
                const int64_t x = chunk.value("x", int64_t{0});
                const int64_t y = chunk.value("y", int64_t{0});
                const uint32_t width = chunk.value("width", 0u);
                const uint32_t height = chunk.value("height", 0u);
                if (x < 0 || y < 0) {
                    setError(error, "Negative infinite-map chunks cannot be represented.");
                    return false;
                }
                if (x + static_cast<int64_t>(width) > UINT32_MAX
                    || y + static_cast<int64_t>(height) > UINT32_MAX) {
                    setError(error, "Tiled chunk coordinates exceed the Tilemap editor range.");
                    return false;
                }
                cols = std::max(cols, static_cast<uint32_t>(x) + width);
                rows = std::max(rows, static_cast<uint32_t>(y) + height);
            }
        }
        const uint64_t cellCount64 = static_cast<uint64_t>(cols) * rows;
        if (cols == 0u || rows == 0u || tileWidth == 0u || tileHeight == 0u
            || cellCount64 > TilemapDocument::kMaxMapCells
            || tileLayers.size() > TilemapDocument::kMaxLayerCount
            || cellCount64 * tileLayers.size()
                > TilemapDocument::kMaxStoredLayerCells) {
            setError(error, "Tiled map dimensions exceed the Tilemap editor budget.");
            return false;
        }
        const size_t cellCount = static_cast<size_t>(cellCount64);

        TilemapDocument::Snapshot snapshot;
        snapshot.cols = cols;
        snapshot.rows = rows;
        snapshot.tileWidth = tileWidth;
        snapshot.tileHeight = tileHeight;
        snapshot.defaultTileId = 0u;
        snapshot.activeLayer = 0u;
        snapshot.assetFolders.push_back("Tiles");
        snapshot.shadowMasks.assign(cellCount, ShadowMask_None);

        std::unordered_map<uint32_t, uint32_t> gidToTile;
        uint32_t atlasId = 1u;
        std::set<uint32_t> reservedIds;
        std::vector<std::pair<uint32_t, TilesetData>> tilesets;
        const Json tilesetEntries = root.value("tilesets", Json::array());
        if (!tilesetEntries.is_array()
            || tilesetEntries.size() > TilemapDocument::kMaxAtlasSources) {
            setError(error, "Tiled tilesets exceed the atlas budget or are not an array.");
            return false;
        }
        tilesets.reserve(tilesetEntries.size());
        uint64_t maxGid = 0;
        for (const auto& tilesetEntry : tilesetEntries) {
            const uint32_t firstGid = tilesetEntry.value("firstgid", 0u);
            TilesetData tileset;
            if (firstGid == 0u) {
                setError(error, "A Tiled tileset has no valid first GID.");
                return false;
            }
            if (!loadTileset(tilesetEntry, mapPath, tileset, report, error)) {
                return false;
            }
            // Reserve explicit AY IDs across tilesets before assigning any
            // implicit IDs. A grid can omit a transparent cell's metadata
            // even when a visible cell explicitly owns that cell's GID.
            for (const auto& tile : tileset.tiles) {
                if (!tile.is_object()) continue;
                const auto explicitId = propertyUInt(
                    tile.value("properties", Json::array()), "ayTileId");
                if (explicitId && (*explicitId == 0u || !reservedIds.insert(*explicitId).second)) {
                    setError(error, "Tiled tilesets map multiple cells to the same AY Tile ID.");
                    return false;
                }
                if (tileset.image.empty()) {
                    const auto localId = tile.value("id", UINT32_MAX);
                    maxGid = std::max(maxGid, static_cast<uint64_t>(firstGid) + localId);
                }
            }
            if (!tileset.image.empty() && tileset.tileCount > 0u) {
                maxGid = std::max(maxGid, static_cast<uint64_t>(firstGid) + tileset.tileCount - 1u);
            }
            tilesets.emplace_back(firstGid, std::move(tileset));
        }
        // Synthetic IDs must leave all ordinary in-range GID defaults intact.
        uint32_t nextFreshTileId = static_cast<uint32_t>(
            std::min<uint64_t>(maxGid, kTiledGidMask)) + 1u;
        for (const auto& [firstGid, tileset] : tilesets) {
            if (tileset.hasWangSets) {
                appendWarning(report,
                    "Tiled Wang Sets were not converted to AY neighbor-mask terrains; visible tiles were imported.");
            }
            if (tileset.image.empty()) {
                if (!importCollectionTileset(tileset, firstGid, snapshot,
                    gidToTile, reservedIds, nextFreshTileId, atlasId, error)) return false;
                continue;
            }
            if (tileset.tileWidth == 0u || tileset.tileHeight == 0u
                || tileset.columns == 0u || tileset.tileCount == 0u
                || tileset.imageWidth == 0u || tileset.imageHeight == 0u) {
                setError(error, "A Tiled tileset has incomplete grid/image metadata.");
                return false;
            }
            const uint64_t rowCount =
                (static_cast<uint64_t>(tileset.tileCount) + tileset.columns - 1u)
                / tileset.columns;
            if (tileset.columns > TilemapDocument::kMaxAtlasCells
                || rowCount > TilemapDocument::kMaxAtlasCells) {
                setError(error, "A Tiled tileset grid exceeds the editor budget.");
                return false;
            }
            const uint64_t pitchX = static_cast<uint64_t>(tileset.tileWidth)
                + tileset.spacing;
            const uint64_t pitchY = static_cast<uint64_t>(tileset.tileHeight)
                + tileset.spacing;
            const uint64_t imageRight = static_cast<uint64_t>(tileset.margin)
                + (tileset.columns - 1u) * pitchX + tileset.tileWidth;
            const uint64_t imageBottom = static_cast<uint64_t>(tileset.margin)
                + (rowCount - 1u) * pitchY + tileset.tileHeight;
            if (tileset.tileCount > TilemapDocument::kMaxTileAssets
                    - snapshot.tileAssets.size()
                || static_cast<uint64_t>(tileset.columns) * rowCount
                    > TilemapDocument::kMaxAtlasCells
                || snapshot.tileAtlases.size() >= TilemapDocument::kMaxAtlasSources
                || imageRight > tileset.imageWidth
                || imageBottom > tileset.imageHeight
                || static_cast<uint64_t>(firstGid) + tileset.tileCount - 1u
                    > kTiledGidMask) {
                setError(error, "A Tiled tileset exceeds the atlas, GID, or editor budget.");
                return false;
            }
            TileAtlasSource atlas;
            atlas.atlasId = atlasId++;
            atlas.name = tileset.name.empty()
                ? std::filesystem::u8path(tileset.image).stem().string()
                : tileset.name;
            atlas.sourcePath = std::filesystem::absolute(
                mapPath.parent_path() / std::filesystem::u8path(tileset.image))
                .lexically_normal().string();
            atlas.imageWidth = tileset.imageWidth;
            atlas.imageHeight = tileset.imageHeight;
            atlas.tileWidth = tileset.tileWidth;
            atlas.tileHeight = tileset.tileHeight;
            atlas.marginX = atlas.marginY = tileset.margin;
            atlas.spacingX = atlas.spacingY = tileset.spacing;
            atlas.columns = tileset.columns;
            atlas.rows = static_cast<uint32_t>(rowCount);
            atlas.layout = TileAtlasLayout::Grid;
            snapshot.tileAtlases.emplace(atlas.atlasId, atlas);
            const std::string folder = "Tiles/" + atlas.name;
            snapshot.assetFolders.push_back(folder);

            std::unordered_map<uint32_t, const Json*> definitions;
            if (!tileset.tiles.is_array()) {
                setError(error, "Tiled tileset tile definitions must be an array.");
                return false;
            }
            for (const Json& definition : tileset.tiles) {
                if (!definition.is_object()) {
                    setError(error, "A Tiled tile definition is invalid.");
                    return false;
                }
                const uint32_t localId = definition.value("id", UINT32_MAX);
                if (localId >= tileset.tileCount
                    || !definitions.emplace(localId, &definition).second) {
                    setError(error, "A Tiled tile ID is duplicated or outside its tileset.");
                    return false;
                }
            }
            std::unordered_map<uint32_t, uint32_t> localToInternal;
            for (uint32_t localId = 0u; localId < tileset.tileCount; ++localId) {
                const auto foundDefinition = definitions.find(localId);
                const Json* definition = foundDefinition == definitions.end()
                    ? nullptr : foundDefinition->second;
                const auto explicitId = definition == nullptr ? std::nullopt
                    : propertyUInt(definition->value("properties", Json::array()), "ayTileId");
                const uint32_t gid = firstGid + localId;
                const uint32_t tileId = explicitId ? *explicitId
                    : allocateImplicitTileId(gid, reservedIds, nextFreshTileId);
                localToInternal[localId] = tileId;
                if (!gidToTile.emplace(gid, tileId).second) {
                    setError(error, "Tiled tileset GID ranges overlap.");
                    return false;
                }
                TileAssetEntry asset;
                asset.tileId = tileId;
                asset.name = definition == nullptr
                    ? atlas.name + " " + std::to_string(localId)
                    : definition->value("class",
                        definition->value("type", atlas.name + " "
                            + std::to_string(localId)));
                asset.folder = folder;
                asset.atlasId = atlas.atlasId;
                asset.sourceX = static_cast<uint32_t>(tileset.margin
                    + (localId % tileset.columns) * pitchX);
                asset.sourceY = static_cast<uint32_t>(tileset.margin
                    + (localId / tileset.columns) * pitchY);
                asset.sourceWidth = tileset.tileWidth;
                asset.sourceHeight = tileset.tileHeight;
                snapshot.tileAssets.emplace(tileId, std::move(asset));
                if (definition != nullptr) {
                    const Json properties = definition->value(
                        "properties", Json::array());
                    if (const auto flags = propertyUInt(
                            properties, "ayCollisionFlags")) {
                        snapshot.collisionFlags[tileId] = *flags;
                    } else if (definition->contains("objectgroup")) {
                        snapshot.collisionFlags[tileId] = 1u;
                    }
                }
            }
            for (const auto& definition : tileset.tiles) {
                if (!definition.contains("animation")) continue;
                const uint32_t localId = definition.value("id", UINT32_MAX);
                if (!localToInternal.contains(localId)) continue;
                std::vector<TileAnimationFrame> frames;
                for (const auto& frame : definition.at("animation")) {
                    const uint32_t frameLocal = frame.value("tileid", UINT32_MAX);
                    if (!localToInternal.contains(frameLocal)) continue;
                    frames.push_back({localToInternal.at(frameLocal),
                                      frame.value("duration", 100u)});
                }
                if (!frames.empty()) {
                    snapshot.animations[localToInternal.at(localId)]
                        = std::move(frames);
                }
            }
        }

        if (!importEditorMetadata(root.value("properties", Json::array()),
                                  snapshot, error)) return false;
        const TerrainTileIndex terrainTiles = indexTerrainTiles(
            snapshot.terrains);

        bool warnedFlip = false;
        auto writeData = [&](TilemapLayer& layer, const Json& data,
                             std::string_view encoding,
                             std::string_view compression,
                             uint32_t offsetX, uint32_t offsetY,
                             uint32_t width, uint32_t height) -> bool {
            const uint64_t expected64 = static_cast<uint64_t>(width) * height;
            if (width == 0u || height == 0u
                || expected64 > TilemapDocument::kMaxMapCells) {
                setError(error, "Tiled tile layer dimensions exceed the editor budget.");
                return false;
            }
            std::vector<uint32_t> gids;
            if (!decodeGids(data, encoding, compression,
                            static_cast<size_t>(expected64), gids, error)) return false;
            for (size_t index = 0u; index < gids.size(); ++index) {
                const uint32_t raw = gids[index];
                const uint32_t gid = raw & kTiledGidMask;
                if ((raw & kTiledTransformMask) != 0u && !warnedFlip) {
                    appendWarning(report,
                        "Tiled per-cell flip/rotation flags were removed; AY Tilemap has no per-cell transform field yet.");
                    warnedFlip = true;
                }
                const uint32_t x = offsetX + static_cast<uint32_t>(index % width);
                const uint32_t tiledY = offsetY + static_cast<uint32_t>(index / width);
                if (x >= cols || tiledY >= rows) continue;
                const uint32_t ayRow = rows - 1u - tiledY;
                const size_t output = static_cast<size_t>(ayRow) * cols + x;
                if (gid == 0u) {
                    layer.tiles[output] = 0u;
                } else if (const auto found = gidToTile.find(gid);
                           found != gidToTile.end()) {
                    layer.tiles[output] = found->second;
                } else {
                    setError(error, "A Tiled layer references GID "
                        + std::to_string(gid) + " outside every tileset.");
                    return false;
                }
            }
            return true;
        };

        for (const auto& sourceLayer : tileLayers) {
            TilemapLayer layer;
            layer.name = sourceLayer.value("name", std::string("Layer"));
            layer.visible = sourceLayer.value("visible", true);
            layer.tiles.assign(cellCount, 0u);
            layer.terrainIds.assign(cellCount, 0u);
            const std::string encoding = sourceLayer.value("encoding", std::string{});
            const std::string compression = sourceLayer.value("compression", std::string{});
            const Json chunks = sourceLayer.value("chunks", Json::array());
            if (chunks.is_array() && !chunks.empty()) {
                for (const auto& chunk : chunks) {
                    if (!writeData(layer, chunk.value("data", Json::array()),
                                   chunk.value("encoding", encoding),
                                   chunk.value("compression", compression),
                                   chunk.value("x", 0u), chunk.value("y", 0u),
                                   chunk.value("width", 0u),
                                   chunk.value("height", 0u))) return false;
                }
            } else if (!writeData(
                    layer, sourceLayer.value("data", Json::array()),
                    encoding, compression,
                    sourceLayer.value("x", 0u), sourceLayer.value("y", 0u),
                    sourceLayer.value("width", cols),
                    sourceLayer.value("height", rows))) {
                return false;
            }
            std::optional<std::string> terrainIds;
            if (!stringProperty(sourceLayer.value("properties", Json::array()),
                                "ayTerrainIds", terrainIds, error)) return false;
            if (terrainIds) {
                const Json stored = Json::parse(*terrainIds);
                if (!stored.is_array() || stored.size() != cellCount) {
                    setError(error, "AY Tiled layer terrain IDs do not match the grid.");
                    return false;
                }
                for (size_t index = 0u; index < cellCount; ++index) {
                    const uint32_t terrainId = stored[index].get<uint32_t>();
                    if (terrainId == 0u) continue;
                    const auto found = terrainTiles.find(terrainId);
                    if (found == terrainTiles.end()) {
                        setError(error, "AY Tiled layer refers to an unknown terrain.");
                        return false;
                    }
                    const uint32_t tileId = layer.tiles[index];
                    if (found->second.contains(tileId)) {
                        layer.terrainIds[index] = terrainId;
                    } else {
                        appendWarning(report,
                            "A Tiled-edited tile no longer matches its AY terrain; its terrain provenance was dropped.");
                    }
                }
            }
            snapshot.layers.push_back(std::move(layer));
        }

        for (const auto& property : root.value("properties", Json::array())) {
            const std::string name = property.value("name", std::string{});
            if (name == "ayShadowColor") {
                snapshot.shadowColorRgba = propertyUInt(
                    root.at("properties"), name).value_or(snapshot.shadowColorRgba);
            } else if (name == "ayShadowMasks" && property.contains("value")
                       && property.at("value").is_string()) {
                const Json masks = Json::parse(
                    property.at("value").get<std::string>());
                if (masks.is_array() && masks.size() == cellCount) {
                    for (size_t index = 0u; index < cellCount; ++index) {
                        snapshot.shadowMasks[index] = static_cast<uint8_t>(
                            masks[index].get<uint32_t>() & ShadowMask_All);
                    }
                }
            }
        }
        TilemapDocument imported;
        imported.restore(snapshot, true);
        destination = std::move(imported);
        return true;
    } catch (const std::exception& exception) {
        setError(error, std::string("Invalid Tiled map fields: ")
            + exception.what());
        return false;
    }
}

bool importTiledMapDocument(const std::string& path,
                            TilemapDocument& destination,
                            TiledMapExchangeReport* report,
                            std::string* error)
{
    if (report != nullptr) report->warnings.clear();
    if (error != nullptr) error->clear();
    const std::filesystem::path mapPath =
        std::filesystem::absolute(std::filesystem::u8path(path))
            .lexically_normal();
    Json root;
    if (!readJson(mapPath, root, error)) return false;
    return importTiledMapRoot(root, mapPath, destination, report, error);
}

bool importTiledTilesetAssets(const std::string& path,
                              TilemapDocument& destination,
                              TiledMapExchangeReport* report,
                              std::string* error)
{
    if (report != nullptr) report->warnings.clear();
    if (error != nullptr) error->clear();
    if (destination.cols() == 0u || destination.rows() == 0u) {
        setError(error, "Create or open a tilemap before importing a tileset.");
        return false;
    }
    try {
        const std::filesystem::path source = std::filesystem::absolute(
            std::filesystem::u8path(path)).lexically_normal();
        std::string extension = source.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
            [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (extension != ".tsx" && extension != ".tsj"
            && extension != ".json") {
            setError(error, "Choose a Tiled TSX or JSON tileset.");
            return false;
        }
        const auto utf8Name = source.filename().u8string();
        const std::string sourceName(utf8Name.begin(), utf8Name.end());
        Json root = {
            {"orientation", "orthogonal"}, {"width", 1u}, {"height", 1u},
            {"tilewidth", 1u}, {"tileheight", 1u},
            {"tilesets", Json::array({Json{{"firstgid", 1u},
                                            {"source", sourceName}}})},
            {"layers", Json::array({Json{{"type", "tilelayer"},
                                          {"name", "Import"},
                                          {"width", 1u}, {"height", 1u},
                                          {"data", Json::array({0u})}}})},
        };
        TilemapDocument parsed;
        if (!importTiledMapRoot(root, source, parsed, report, error)) {
            return false;
        }
        const TilemapDocument::Snapshot imported = parsed.snapshot();
        TilemapDocument::Snapshot merged = destination.snapshot();
        if (imported.tileAssets.empty()
            || imported.tileAssets.size() > TilemapDocument::kMaxTileAssets
                - merged.tileAssets.size()
            || imported.tileAtlases.size() > TilemapDocument::kMaxAtlasSources
                - merged.tileAtlases.size()
            || merged.assetFolders.size() >= TilemapDocument::kMaxAssetFolders) {
            setError(error, "The imported tileset exceeds the tilemap asset budget.");
            return false;
        }

        std::set<uint32_t> usedAtlasIds;
        for (const auto& [id, atlas] : merged.tileAtlases) usedAtlasIds.insert(id);
        std::set<uint32_t> usedTileIds;
        usedTileIds.insert(merged.defaultTileId);
        for (const auto& [id, asset] : merged.tileAssets) usedTileIds.insert(id);
        for (const auto& [id, flags] : merged.collisionFlags) usedTileIds.insert(id);
        for (const auto& [id, frames] : merged.animations) {
            usedTileIds.insert(id);
            for (const auto& frame : frames) usedTileIds.insert(frame.tileId);
        }
        for (const auto& layer : merged.layers) {
            usedTileIds.insert(layer.tiles.begin(), layer.tiles.end());
        }
        for (const auto& [id, stamp] : merged.tileStamps) {
            for (const auto& cell : stamp.cells) usedTileIds.insert(cell.tileId);
        }
        for (const auto& [id, terrain] : merged.terrains) {
            usedTileIds.insert(terrain.fallbackTileId);
            for (const auto& rule : terrain.rules) usedTileIds.insert(rule.tileId);
        }
        auto allocate = [](std::set<uint32_t>& used, uint32_t preferred,
                           uint64_t& cursor) -> std::optional<uint32_t> {
            if (preferred != 0u && used.insert(preferred).second) {
                return preferred;
            }
            while (cursor <= UINT32_MAX
                   && used.contains(static_cast<uint32_t>(cursor))) {
                ++cursor;
            }
            if (cursor > UINT32_MAX) return std::nullopt;
            const uint32_t result = static_cast<uint32_t>(cursor++);
            used.insert(result);
            return result;
        };

        uint64_t nextAtlasId = 1u;
        std::map<uint32_t, uint32_t> atlasRemap;
        for (const auto& [oldId, sourceAtlas] : imported.tileAtlases) {
            const auto newId = allocate(usedAtlasIds, oldId, nextAtlasId);
            if (!newId) {
                setError(error, "No atlas ID is available for the tileset.");
                return false;
            }
            TileAtlasSource atlas = sourceAtlas;
            atlas.atlasId = *newId;
            merged.tileAtlases.emplace(*newId, std::move(atlas));
            atlasRemap.emplace(oldId, *newId);
        }

        const auto utf8Stem = source.stem().u8string();
        const std::string folderBase = "Tiles/"
            + std::string(utf8Stem.begin(), utf8Stem.end());
        std::string folder = folderBase;
        for (uint32_t suffix = 2u;
             std::find(merged.assetFolders.begin(), merged.assetFolders.end(),
                       folder) != merged.assetFolders.end(); ++suffix) {
            folder = folderBase + " " + std::to_string(suffix);
        }
        merged.assetFolders.push_back(folder);

        uint64_t nextTileId = 1u;
        std::map<uint32_t, uint32_t> tileRemap;
        bool remappedTileIds = false;
        for (const auto& [oldId, sourceAsset] : imported.tileAssets) {
            const auto newId = allocate(usedTileIds, oldId, nextTileId);
            if (!newId) {
                setError(error, "No tile ID is available for the tileset.");
                return false;
            }
            TileAssetEntry asset = sourceAsset;
            asset.tileId = *newId;
            asset.atlasId = atlasRemap.at(sourceAsset.atlasId);
            asset.folder = folder;
            merged.tileAssets.emplace(*newId, std::move(asset));
            tileRemap.emplace(oldId, *newId);
            remappedTileIds = remappedTileIds || oldId != *newId;
        }
        for (const auto& [oldId, flags] : imported.collisionFlags) {
            merged.collisionFlags.emplace(tileRemap.at(oldId), flags);
        }
        for (const auto& [oldId, sourceFrames] : imported.animations) {
            std::vector<TileAnimationFrame> frames = sourceFrames;
            for (auto& frame : frames) frame.tileId = tileRemap.at(frame.tileId);
            merged.animations.emplace(tileRemap.at(oldId), std::move(frames));
        }
        TilemapDocument candidate = destination;
        candidate.restore(merged, true);
        destination = std::move(candidate);
        if (remappedTileIds) {
            appendWarning(report,
                "Occupied AY Tile IDs were remapped for the imported tileset.");
        }
        return true;
    } catch (const std::exception& exception) {
        setError(error, std::string("Cannot import Tiled tileset: ")
            + exception.what());
        return false;
    }
}

bool exportTiledMapDocument(const TilemapDocument& document,
                            const std::string& path,
                            TiledMapExchangeReport* report,
                            std::string* error)
{
    if (report != nullptr) report->warnings.clear();
    if (error != nullptr) error->clear();
    const std::filesystem::path mapPath =
        std::filesystem::absolute(std::filesystem::u8path(path))
            .lexically_normal();
    try {
        Json root = {
            {"compressionlevel", -1}, {"height", document.rows()},
            {"infinite", false}, {"layers", Json::array()},
            {"nextlayerid", static_cast<uint32_t>(document.layerCount() + 1u)},
            {"nextobjectid", 1}, {"orientation", "orthogonal"},
            {"renderorder", "right-down"}, {"tiledversion", "1.11.2"},
            {"tileheight", document.tileHeight()},
            {"tilesets", Json::array()}, {"tilewidth", document.tileWidth()},
            {"type", "map"}, {"version", "1.10"},
            {"width", document.cols()}};

        std::unordered_map<uint32_t, uint32_t> tileToGid;
        uint32_t nextFirstGid = 1u;
        for (const auto& [atlasId, atlas] : document.tileAtlases()) {
            if (atlas.layout == TileAtlasLayout::Regions) continue;
            if (atlas.columns == 0u || atlas.rows == 0u) {
                setError(error, "A Grid atlas has no cells for Tiled export.");
                return false;
            }
            const uint64_t tileCount64 = static_cast<uint64_t>(atlas.columns)
                * atlas.rows;
            if (tileCount64 == 0u || tileCount64 > kTiledGidMask
                || static_cast<uint64_t>(nextFirstGid) + tileCount64 - 1u
                    > kTiledGidMask) {
                setError(error, "Atlas GID range exceeds Tiled limits.");
                return false;
            }
            const uint32_t tileCount = static_cast<uint32_t>(tileCount64);
            Json tileset = {
                {"columns", atlas.columns},
                {"firstgid", nextFirstGid},
                {"image", relativeImagePath(document, atlas, mapPath)},
                {"imageheight", atlas.imageHeight},
                {"imagewidth", atlas.imageWidth},
                {"margin", atlas.marginX}, {"name", atlas.name},
                {"spacing", atlas.spacingX}, {"tilecount", tileCount},
                {"tileheight", atlas.tileHeight},
                {"tilewidth", atlas.tileWidth}, {"tiles", Json::array()}};
            if (atlas.marginX != atlas.marginY
                || atlas.spacingX != atlas.spacingY) {
                appendWarning(report,
                    "Tiled stores one margin/spacing value; Y values were normalized to X.");
            }
            std::set<uint32_t> occupiedLocalIds;
            for (const auto& [tileId, asset] : document.tileAssets()) {
                if (asset.atlasId != atlasId) continue;
                if (asset.sourceX < atlas.marginX || asset.sourceY < atlas.marginY) {
                    setError(error, "A tile source rectangle is outside its Grid atlas.");
                    return false;
                }
                const uint64_t pitchX = static_cast<uint64_t>(atlas.tileWidth)
                    + atlas.spacingX;
                const uint64_t pitchY = static_cast<uint64_t>(atlas.tileHeight)
                    + atlas.spacingY;
                const uint32_t deltaX = asset.sourceX - atlas.marginX;
                const uint32_t deltaY = asset.sourceY - atlas.marginY;
                if (pitchX == 0u || pitchY == 0u || deltaX % pitchX != 0u
                    || deltaY % pitchY != 0u) {
                    setError(error, "A tile region does not align to its Grid atlas.");
                    return false;
                }
                const uint64_t localId64 = (deltaY / pitchY) * atlas.columns
                    + (deltaX / pitchX);
                if (localId64 >= tileCount) {
                    setError(error, "Grid atlas contains an invalid source cell.");
                    return false;
                }
                const uint32_t localId = static_cast<uint32_t>(localId64);
                if (!occupiedLocalIds.insert(localId).second) {
                    setError(error, "Grid atlas contains duplicate or invalid source cells.");
                    return false;
                }
                tileToGid[tileId] = nextFirstGid + localId;
                Json tile = {
                    {"id", localId}, {"class", asset.name},
                    {"properties", Json::array({
                        {{"name", "ayTileId"}, {"type", "string"},
                         {"value", std::to_string(tileId)}}})}};
                const uint32_t flags = document.collisionFlagsFor(tileId);
                if (flags != 0u) {
                    tile["properties"].push_back({
                        {"name", "ayCollisionFlags"}, {"type", "string"},
                        {"value", std::to_string(flags)}});
                    tile["objectgroup"] = {
                        {"draworder", "index"}, {"id", 1},
                        {"name", "Collision"},
                        {"objects", Json::array({{
                            {"height", atlas.tileHeight}, {"id", 1},
                            {"name", "Collision"}, {"rotation", 0},
                            {"type", ""}, {"visible", true},
                            {"width", atlas.tileWidth}, {"x", 0}, {"y", 0}
                        }})},
                        {"opacity", 1.0}, {"type", "objectgroup"},
                        {"visible", true}, {"x", 0}, {"y", 0}
                    };
                }
                const auto animation = document.animations().find(tileId);
                if (animation != document.animations().end()) {
                    tile["animation"] = Json::array();
                    for (const TileAnimationFrame& frame : animation->second) {
                        const auto frameAsset = document.tileAsset(frame.tileId);
                        if (frameAsset == nullptr || frameAsset->atlasId != atlasId) {
                            appendWarning(report,
                                "Cross-atlas animation frames were omitted from Tiled export.");
                            continue;
                        }
                        const uint32_t frameLocal =
                            ((frameAsset->sourceY - atlas.marginY) / pitchY)
                                * atlas.columns
                            + ((frameAsset->sourceX - atlas.marginX) / pitchX);
                        tile["animation"].push_back({
                            {"duration", frame.durationMs},
                            {"tileid", frameLocal}});
                    }
                }
                tileset["tiles"].push_back(std::move(tile));
            }
            root["tilesets"].push_back(std::move(tileset));
            nextFirstGid += tileCount;
        }

        std::vector<uint32_t> regionTileIds;
        uint32_t largestRegionWidth = 0u;
        uint32_t largestRegionHeight = 0u;
        for (const auto& [tileId, asset] : document.tileAssets()) {
            const TileAtlasSource* atlas = document.tileAtlas(asset.atlasId);
            if (atlas == nullptr || atlas->layout != TileAtlasLayout::Regions) {
                continue;
            }
            if (asset.sourceWidth == 0u || asset.sourceHeight == 0u
                || static_cast<uint64_t>(asset.sourceX) + asset.sourceWidth
                    > atlas->imageWidth
                || static_cast<uint64_t>(asset.sourceY) + asset.sourceHeight
                    > atlas->imageHeight) {
                setError(error, "A Regions tile has an invalid source rectangle.");
                return false;
            }
            regionTileIds.push_back(tileId);
            largestRegionWidth = std::max(largestRegionWidth, asset.sourceWidth);
            largestRegionHeight = std::max(largestRegionHeight, asset.sourceHeight);
        }
        if (!regionTileIds.empty()) {
            if (nextFirstGid > kTiledGidMask
                || regionTileIds.size()
                    > static_cast<uint64_t>(kTiledGidMask) - nextFirstGid + 1u) {
                setError(error, "Regions tile GID range exceeds Tiled limits.");
                return false;
            }
            appendWarning(report,
                "Regions tiles were exported as one image collection; original tileset grouping and local IDs were normalized.");
            Json collection = {
                {"columns", 0}, {"firstgid", nextFirstGid},
                {"name", "AY Regions"},
                {"tilecount", regionTileIds.size()},
                {"tileheight", largestRegionHeight},
                {"tilewidth", largestRegionWidth},
                {"tiles", Json::array()}};
            for (size_t index = 0u; index < regionTileIds.size(); ++index) {
                tileToGid[regionTileIds[index]] = nextFirstGid
                    + static_cast<uint32_t>(index);
            }
            for (size_t index = 0u; index < regionTileIds.size(); ++index) {
                const uint32_t tileId = regionTileIds[index];
                const TileAssetEntry& asset = *document.tileAsset(tileId);
                const TileAtlasSource& atlas = *document.tileAtlas(asset.atlasId);
                Json tile = {
                    {"id", index}, {"class", asset.name},
                    {"image", relativeImagePath(document, atlas, mapPath)},
                    {"imagewidth", atlas.imageWidth},
                    {"imageheight", atlas.imageHeight},
                    {"x", asset.sourceX}, {"y", asset.sourceY},
                    {"width", asset.sourceWidth},
                    {"height", asset.sourceHeight},
                    {"properties", Json::array({
                        {{"name", "ayTileId"}, {"type", "string"},
                         {"value", std::to_string(tileId)}}})}};
                const uint32_t flags = document.collisionFlagsFor(tileId);
                if (flags != 0u) {
                    tile["properties"].push_back({
                        {"name", "ayCollisionFlags"}, {"type", "string"},
                        {"value", std::to_string(flags)}});
                }
                const auto animation = document.animations().find(tileId);
                if (animation != document.animations().end()) {
                    tile["animation"] = Json::array();
                    for (const TileAnimationFrame& frame : animation->second) {
                        const auto found = tileToGid.find(frame.tileId);
                        if (found == tileToGid.end()
                            || found->second < nextFirstGid) {
                            appendWarning(report,
                                "Animation frames outside the Regions collection were omitted from Tiled export.");
                            continue;
                        }
                        tile["animation"].push_back({
                            {"duration", frame.durationMs},
                            {"tileid", found->second - nextFirstGid}});
                    }
                }
                collection["tiles"].push_back(std::move(tile));
            }
            root["tilesets"].push_back(std::move(collection));
        }

        const TerrainTileIndex terrainTiles = indexTerrainTiles(
            document.terrains());
        uint32_t layerId = 1u;
        for (const TilemapLayer& layer : document.layers()) {
            Json data = Json::array();
            for (uint32_t tiledY = 0u; tiledY < document.rows(); ++tiledY) {
                const uint32_t ayRow = document.rows() - 1u - tiledY;
                for (uint32_t col = 0u; col < document.cols(); ++col) {
                    const uint32_t tileId = layer.tiles[
                        static_cast<size_t>(ayRow) * document.cols() + col];
                    if (tileId == 0u) {
                        data.push_back(0u);
                    } else if (const auto found = tileToGid.find(tileId);
                               found != tileToGid.end()) {
                        data.push_back(found->second);
                    } else {
                        setError(error, "Tile " + std::to_string(tileId)
                            + " is used by a layer but has no exportable Grid atlas cell.");
                        return false;
                    }
                }
            }
            Json tiledLayer = {
                {"data", std::move(data)}, {"height", document.rows()},
                {"id", layerId++}, {"name", layer.name},
                {"opacity", 1.0}, {"type", "tilelayer"},
                {"visible", layer.visible}, {"width", document.cols()},
                {"x", 0}, {"y", 0}};
            if (std::any_of(layer.terrainIds.begin(), layer.terrainIds.end(),
                            [](uint32_t id) { return id != 0u; })) {
                if (layer.terrainIds.size() != layer.tiles.size()) {
                    setError(error, "AY terrain provenance does not match its layer grid.");
                    return false;
                }
                for (size_t index = 0u; index < layer.terrainIds.size(); ++index) {
                    const uint32_t terrainId = layer.terrainIds[index];
                    if (terrainId == 0u) continue;
                    const auto found = terrainTiles.find(terrainId);
                    if (found == terrainTiles.end()) {
                        setError(error, "AY terrain provenance refers to an unknown definition.");
                        return false;
                    }
                    if (!found->second.contains(layer.tiles[index])) {
                        setError(error, "AY terrain provenance disagrees with its visible tile.");
                        return false;
                    }
                }
                tiledLayer["properties"] = Json::array({
                    {{"name", "ayTerrainIds"}, {"type", "string"},
                     {"value", Json(layer.terrainIds).dump()}}});
            }
            root["layers"].push_back(std::move(tiledLayer));
        }
        root["properties"] = Json::array({
            {{"name", "ayShadowColor"}, {"type", "string"},
             {"value", std::to_string(document.shadowColor())}},
            {{"name", "ayShadowMasks"}, {"type", "string"},
             {"value", Json(document.shadowMasks()).dump()}}});

        if (!document.terrains().empty() || !document.tileStamps().empty()) {
            bool semanticStamps = false;
            bool shadowStamps = false;
            for (const auto& [stampId, stamp] : document.tileStamps()) {
                (void)stampId;
                for (const TileStampCell& cell : stamp.cells) {
                    semanticStamps = semanticStamps || cell.terrainId != 0u;
                    shadowStamps = shadowStamps || cell.shadowMask.has_value();
                }
            }
            Json metadata = {{"version", shadowStamps ? 3u
                                 : (semanticStamps ? 2u : 1u)},
                             {"terrains", Json::array()},
                             {"stamps", Json::array()}};
            const auto exportable = [&](uint32_t tileId) {
                return tileId == 0u || tileToGid.contains(tileId);
            };
            for (const auto& [terrainId, terrain] : document.terrains()) {
                if (!exportable(terrain.fallbackTileId)) {
                    setError(error, "AY terrain fallback tile has no Tiled atlas cell.");
                    return false;
                }
                Json entry = {{"terrainId", terrainId}, {"name", terrain.name},
                              {"fallbackTileId", terrain.fallbackTileId},
                              {"rules", Json::array()}};
                for (const AutoTileRule& rule : terrain.rules) {
                    if (!exportable(rule.tileId)) {
                        setError(error, "AY terrain rule tile has no Tiled atlas cell.");
                        return false;
                    }
                    entry["rules"].push_back({
                        {"matchMask", rule.matchMask},
                        {"neighborMask", rule.neighborMask},
                        {"tileId", rule.tileId}});
                }
                metadata["terrains"].push_back(std::move(entry));
            }
            for (const auto& [stampId, stamp] : document.tileStamps()) {
                Json entry = {{"stampId", stampId}, {"name", stamp.name},
                              {"cells", Json::array()}};
                for (const TileStampCell& cell : stamp.cells) {
                    if (!exportable(cell.tileId)) {
                        setError(error, "AY Stamp tile has no Tiled atlas cell.");
                        return false;
                    }
                    Json cellEntry = {
                        {"offsetCol", cell.offsetCol},
                        {"offsetRow", cell.offsetRow},
                        {"tileId", cell.tileId}};
                    if (cell.terrainId != 0u) {
                        cellEntry["terrainId"] = cell.terrainId;
                    }
                    if (cell.shadowMask) {
                        cellEntry["shadowMask"] = *cell.shadowMask;
                    }
                    entry["cells"].push_back(std::move(cellEntry));
                }
                metadata["stamps"].push_back(std::move(entry));
            }
            root["properties"].push_back({
                {"name", "ayEditorMetadata"}, {"type", "string"},
                {"value", metadata.dump()}});
        }

        std::error_code directoryError;
        std::filesystem::create_directories(mapPath.parent_path(), directoryError);
        if (directoryError) {
            setError(error, "Could not create Tiled export directory: "
                + directoryError.message());
            return false;
        }
        const std::filesystem::path temporary = mapPath.string() + ".tmp";
        {
            std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
            if (!output) {
                setError(error, "Could not open Tiled export file for writing.");
                return false;
            }
            output << root.dump(2) << '\n';
            if (!output) {
                setError(error, "Could not write Tiled export file.");
                return false;
            }
        }
        std::error_code replaceError;
        std::filesystem::rename(temporary, mapPath, replaceError);
        if (replaceError) {
            std::filesystem::remove(mapPath, replaceError);
            replaceError.clear();
            std::filesystem::rename(temporary, mapPath, replaceError);
        }
        if (replaceError) {
            setError(error, "Could not replace Tiled export file: "
                + replaceError.message());
            return false;
        }
        return true;
    } catch (const std::exception& exception) {
        setError(error, std::string("Could not export Tiled map: ")
            + exception.what());
        return false;
    }
}

} // namespace ayt::ay2d::editor

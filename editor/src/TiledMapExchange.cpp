#include <AY2DEditor/TiledMapExchange.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <unordered_map>

namespace ayt::ay2d::editor {
namespace {

using Json = nlohmann::json;

constexpr uint32_t kTiledFlipMask = 0xe0000000u;
constexpr uint32_t kTiledGidMask = ~kTiledFlipMask;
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

std::optional<std::string> xmlAttribute(const std::string& tag,
                                        const std::string& name)
{
    const std::string marker = name + "=\"";
    const size_t begin = tag.find(marker);
    if (begin == std::string::npos) return std::nullopt;
    const size_t valueBegin = begin + marker.size();
    const size_t end = tag.find('"', valueBegin);
    if (end == std::string::npos) return std::nullopt;
    return tag.substr(valueBegin, end - valueBegin);
}

uint32_t xmlUInt(const std::string& tag, const std::string& name,
                 uint32_t fallback = 0u)
{
    const auto text = xmlAttribute(tag, name);
    if (!text) return fallback;
    try {
        const unsigned long long value = std::stoull(*text);
        return value > (std::numeric_limits<uint32_t>::max)()
            ? fallback : static_cast<uint32_t>(value);
    } catch (...) {
        return fallback;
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
    Json tiles = Json::array();
};

bool parseTsx(const std::filesystem::path& path, TilesetData& result,
              TiledMapExchangeReport* report, std::string* error)
{
    std::string text;
    if (!readText(path, text, error)) return false;
    const size_t tilesetBegin = text.find("<tileset");
    const size_t tilesetEnd = text.find('>', tilesetBegin);
    const size_t imageBegin = text.find("<image", tilesetEnd);
    const size_t imageEnd = text.find('>', imageBegin);
    if (tilesetBegin == std::string::npos || tilesetEnd == std::string::npos
        || imageBegin == std::string::npos || imageEnd == std::string::npos) {
        setError(error, "External TSX must contain one atlas image: "
            + path.string());
        return false;
    }
    const std::string tilesetTag = text.substr(
        tilesetBegin, tilesetEnd - tilesetBegin + 1u);
    const std::string imageTag = text.substr(
        imageBegin, imageEnd - imageBegin + 1u);
    result.name = xmlAttribute(tilesetTag, "name").value_or(path.stem().string());
    result.tileWidth = xmlUInt(tilesetTag, "tilewidth");
    result.tileHeight = xmlUInt(tilesetTag, "tileheight");
    result.tileCount = xmlUInt(tilesetTag, "tilecount");
    result.columns = xmlUInt(tilesetTag, "columns");
    result.margin = xmlUInt(tilesetTag, "margin");
    result.spacing = xmlUInt(tilesetTag, "spacing");
    result.image = xmlAttribute(imageTag, "source").value_or(std::string{});
    result.imageWidth = xmlUInt(imageTag, "width");
    result.imageHeight = xmlUInt(imageTag, "height");
    if (report != nullptr
        && (text.find("<tile ") != std::string::npos
            || text.find("<tile>") != std::string::npos)) {
        report->warnings.push_back(
            "TSX per-tile properties and animations are not imported yet.");
    }
    return !result.image.empty();
}

bool parseTilesetJson(const Json& root, const std::filesystem::path& owner,
                      TilesetData& result, std::string* error)
{
    if (!root.is_object() || !root.contains("image")) {
        setError(error, "Image-collection Tiled tilesets are not supported.");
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
    result.tiles = root.value("tiles", Json::array());
    return true;
}

bool loadTileset(const Json& entry, const std::filesystem::path& mapPath,
                 TilesetData& result, TiledMapExchangeReport* report,
                 std::string* error)
{
    if (!entry.contains("source")) {
        return parseTilesetJson(entry, mapPath, result, error);
    }
    const std::filesystem::path source = mapPath.parent_path()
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
    std::filesystem::path image = std::filesystem::u8path(result.image);
    if (image.is_relative()) image = source.parent_path() / image;
    result.image = std::filesystem::absolute(image).lexically_normal().string();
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

const Json* tileDefinition(const TilesetData& tileset, uint32_t localId)
{
    if (!tileset.tiles.is_array()) return nullptr;
    const auto found = std::find_if(
        tileset.tiles.begin(), tileset.tiles.end(),
        [localId](const Json& tile) {
            return tile.is_object() && tile.value("id", UINT32_MAX) == localId;
        });
    return found == tileset.tiles.end() ? nullptr : &*found;
}

void appendWarning(TiledMapExchangeReport* report, const std::string& text)
{
    if (report == nullptr) return;
    if (std::find(report->warnings.begin(), report->warnings.end(), text)
        == report->warnings.end()) {
        report->warnings.push_back(text);
    }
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
    return error ? source.generic_string() : relative.generic_string();
}

} // namespace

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
        std::set<uint32_t> internalIds;
        for (const auto& tilesetEntry : root.value(
                 "tilesets", Json::array())) {
            const uint32_t firstGid = tilesetEntry.value("firstgid", 0u);
            TilesetData tileset;
            if (firstGid == 0u || !loadTileset(
                    tilesetEntry, mapPath, tileset, report, error)) {
                return false;
            }
            if (tileset.tileWidth == 0u || tileset.tileHeight == 0u
                || tileset.columns == 0u || tileset.tileCount == 0u
                || tileset.imageWidth == 0u || tileset.imageHeight == 0u) {
                setError(error, "A Tiled tileset has incomplete grid/image metadata.");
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
            atlas.rows = (tileset.tileCount + tileset.columns - 1u)
                / tileset.columns;
            atlas.layout = TileAtlasLayout::Grid;
            snapshot.tileAtlases.emplace(atlas.atlasId, atlas);
            const std::string folder = "Tiles/" + atlas.name;
            snapshot.assetFolders.push_back(folder);

            std::unordered_map<uint32_t, uint32_t> localToInternal;
            for (uint32_t localId = 0u; localId < tileset.tileCount; ++localId) {
                const Json* definition = tileDefinition(tileset, localId);
                uint32_t tileId = firstGid + localId;
                if (definition != nullptr) {
                    tileId = propertyUInt(definition->value(
                        "properties", Json::array()), "ayTileId").value_or(tileId);
                }
                if (tileId == 0u || !internalIds.insert(tileId).second) {
                    setError(error, "Tiled tilesets map multiple cells to the same AY Tile ID.");
                    return false;
                }
                localToInternal[localId] = tileId;
                gidToTile[firstGid + localId] = tileId;
                TileAssetEntry asset;
                asset.tileId = tileId;
                asset.name = definition == nullptr
                    ? atlas.name + " " + std::to_string(localId)
                    : definition->value("class",
                        definition->value("type", atlas.name + " "
                            + std::to_string(localId)));
                asset.folder = folder;
                asset.atlasId = atlas.atlasId;
                asset.sourceX = tileset.margin
                    + (localId % tileset.columns)
                        * (tileset.tileWidth + tileset.spacing);
                asset.sourceY = tileset.margin
                    + (localId / tileset.columns)
                        * (tileset.tileHeight + tileset.spacing);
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

        bool warnedFlip = false;
        auto writeData = [&](TilemapLayer& layer, const Json& data,
                             uint32_t offsetX, uint32_t offsetY,
                             uint32_t width, uint32_t height) -> bool {
            if (width == 0u || height == 0u || !data.is_array() || data.size()
                > static_cast<size_t>(width) * height) {
                setError(error, "Encoded/compressed or oversized tile layer data is unsupported.");
                return false;
            }
            for (size_t index = 0u; index < data.size(); ++index) {
                const uint32_t raw = data[index].get<uint32_t>();
                const uint32_t gid = raw & kTiledGidMask;
                if ((raw & kTiledFlipMask) != 0u && !warnedFlip) {
                    appendWarning(report,
                        "Tiled per-cell flip flags were removed; AY Tilemap has no flip field yet.");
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
            const Json chunks = sourceLayer.value("chunks", Json::array());
            if (chunks.is_array() && !chunks.empty()) {
                for (const auto& chunk : chunks) {
                    if (!writeData(layer, chunk.value("data", Json::array()),
                                   chunk.value("x", 0u), chunk.value("y", 0u),
                                   chunk.value("width", 0u),
                                   chunk.value("height", 0u))) return false;
                }
            } else if (!writeData(
                    layer, sourceLayer.value("data", Json::array()),
                    sourceLayer.value("x", 0u), sourceLayer.value("y", 0u),
                    sourceLayer.value("width", cols),
                    sourceLayer.value("height", rows))) {
                return false;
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
        destination.restore(snapshot, true);
        return true;
    } catch (const std::exception& exception) {
        setError(error, std::string("Invalid Tiled map fields: ")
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
        if (!document.terrains().empty()) {
            appendWarning(report,
                "AY auto-terrain authoring rules are not represented by Tiled; resolved tiles were exported.");
        }
        if (!document.tileStamps().empty()) {
            appendWarning(report,
                "AY reusable Stamp definitions are editor metadata and were not exported to Tiled.");
        }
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
            if (atlas.layout != TileAtlasLayout::Grid || atlas.columns == 0u
                || atlas.rows == 0u) {
                setError(error,
                    "Tiled export requires Grid atlases; reimport free regions as a grid first.");
                return false;
            }
            const uint64_t tileCount64 = static_cast<uint64_t>(atlas.columns)
                * atlas.rows;
            if (tileCount64 == 0u || tileCount64 > UINT32_MAX
                || nextFirstGid > UINT32_MAX - tileCount64) {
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
                const uint32_t pitchX = atlas.tileWidth + atlas.spacingX;
                const uint32_t pitchY = atlas.tileHeight + atlas.spacingY;
                const uint32_t deltaX = asset.sourceX - atlas.marginX;
                const uint32_t deltaY = asset.sourceY - atlas.marginY;
                if (pitchX == 0u || pitchY == 0u || deltaX % pitchX != 0u
                    || deltaY % pitchY != 0u) {
                    setError(error, "A tile region does not align to its Grid atlas.");
                    return false;
                }
                const uint32_t localId = (deltaY / pitchY) * atlas.columns
                    + (deltaX / pitchX);
                if (localId >= tileCount || !occupiedLocalIds.insert(localId).second) {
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
            root["layers"].push_back({
                {"data", std::move(data)}, {"height", document.rows()},
                {"id", layerId++}, {"name", layer.name},
                {"opacity", 1.0}, {"type", "tilelayer"},
                {"visible", layer.visible}, {"width", document.cols()},
                {"x", 0}, {"y", 0}});
        }
        root["properties"] = Json::array({
            {{"name", "ayShadowColor"}, {"type", "string"},
             {"value", std::to_string(document.shadowColor())}},
            {{"name", "ayShadowMasks"}, {"type", "string"},
             {"value", Json(document.shadowMasks()).dump()}}});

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

#include <AY2DEditor/TileAtlasImportModel.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <limits>
#include <map>
#include <optional>
#include <sstream>

namespace ayt::ay2d::editor {
namespace {

constexpr uint64_t kMaxAtlasImagePixels = 64u * 1024u * 1024u;

bool cellHasVisiblePixel(const std::vector<uint8_t>& pixels,
                         uint32_t imageWidth,
                         uint32_t x, uint32_t y,
                         uint32_t width, uint32_t height) noexcept
{
    for (uint32_t row = y; row < y + height; ++row) {
        for (uint32_t column = x; column < x + width; ++column) {
            const size_t pixel = (static_cast<size_t>(row) * imageWidth
                                  + column) * 4u;
            if (pixels[pixel + 3u] != 0u) return true;
        }
    }
    return false;
}

uint32_t averageCellColor(const std::vector<uint8_t>& pixels,
                          uint32_t imageWidth,
                          uint32_t x, uint32_t y,
                          uint32_t width, uint32_t height) noexcept
{
    uint64_t red = 0u;
    uint64_t green = 0u;
    uint64_t blue = 0u;
    uint64_t weight = 0u;
    for (uint32_t row = y; row < y + height; ++row) {
        for (uint32_t column = x; column < x + width; ++column) {
            const size_t pixel = (static_cast<size_t>(row) * imageWidth
                                  + column) * 4u;
            const uint32_t alpha = pixels[pixel + 3u];
            blue += static_cast<uint64_t>(pixels[pixel + 0u]) * alpha;
            green += static_cast<uint64_t>(pixels[pixel + 1u]) * alpha;
            red += static_cast<uint64_t>(pixels[pixel + 2u]) * alpha;
            weight += alpha;
        }
    }
    if (weight == 0u) return 0u;
    return (static_cast<uint32_t>(red / weight) << 24u)
        | (static_cast<uint32_t>(green / weight) << 16u)
        | (static_cast<uint32_t>(blue / weight) << 8u) | 0xffu;
}

std::string lowerAscii(std::string_view value)
{
    std::string result(value);
    std::transform(result.begin(), result.end(), result.begin(),
        [](unsigned char character) {
            return static_cast<char>(std::tolower(character));
        });
    return result;
}

bool parseUnsigned(std::string_view text, uint32_t& value) noexcept
{
    if (text.empty()) return false;
    uint64_t result = 0u;
    for (const unsigned char character : text) {
        if (character < '0' || character > '9') return false;
        result = result * 10u + static_cast<uint64_t>(character - '0');
        if (result > (std::numeric_limits<uint32_t>::max)()) return false;
    }
    value = static_cast<uint32_t>(result);
    return true;
}

std::optional<std::string> xmlAttribute(std::string_view tag,
                                        std::string_view name)
{
    size_t cursor = 0u;
    while ((cursor = tag.find(name, cursor)) != std::string_view::npos) {
        const bool leftBoundary = cursor == 0u
            || std::isspace(static_cast<unsigned char>(tag[cursor - 1u]));
        size_t equal = cursor + name.size();
        while (equal < tag.size() && std::isspace(
                   static_cast<unsigned char>(tag[equal]))) ++equal;
        if (!leftBoundary || equal >= tag.size() || tag[equal] != '=') {
            cursor += name.size();
            continue;
        }
        ++equal;
        while (equal < tag.size() && std::isspace(
                   static_cast<unsigned char>(tag[equal]))) ++equal;
        if (equal >= tag.size() || (tag[equal] != '"' && tag[equal] != '\'')) {
            return std::nullopt;
        }
        const char quote = tag[equal++];
        const size_t end = tag.find(quote, equal);
        if (end == std::string_view::npos) return std::nullopt;
        return std::string(tag.substr(equal, end - equal));
    }
    return std::nullopt;
}

std::string decodeXmlEntities(std::string value)
{
    const std::pair<std::string_view, std::string_view> entities[] = {
        {"&amp;", "&"}, {"&quot;", "\""}, {"&apos;", "'"},
        {"&lt;", "<"}, {"&gt;", ">"}};
    for (const auto& [entity, decoded] : entities) {
        size_t at = 0u;
        while ((at = value.find(entity, at)) != std::string::npos) {
            value.replace(at, entity.size(), decoded);
            at += decoded.size();
        }
    }
    return value;
}

bool metadataDimensionsMatch(TileAtlasMetadataParseResult& result,
                             uint32_t actualWidth,
                             uint32_t actualHeight)
{
    TileAtlasMetadata& metadata = result.metadata;
    if ((metadata.imageWidth != 0u && metadata.imageWidth != actualWidth)
        || (metadata.imageHeight != 0u
            && metadata.imageHeight != actualHeight)) {
        result.error = "Metadata image dimensions do not match the selected image.";
        return false;
    }
    metadata.imageWidth = actualWidth;
    metadata.imageHeight = actualHeight;
    return true;
}

bool buildGridMetadataRegions(TileAtlasMetadataParseResult& result,
                              uint32_t tileCount, uint32_t columns)
{
    TileAtlasMetadata& metadata = result.metadata;
    if (metadata.tileWidth == 0u || metadata.tileHeight == 0u) {
        result.error = "The tileset has no usable tile dimensions.";
        return false;
    }
    const uint64_t pitchX = static_cast<uint64_t>(metadata.tileWidth)
        + metadata.spacingX;
    const uint64_t pitchY = static_cast<uint64_t>(metadata.tileHeight)
        + metadata.spacingY;
    if (columns == 0u) {
        if (metadata.marginX >= metadata.imageWidth
            || pitchX == 0u) {
            result.error = "The tileset grid does not fit the selected image.";
            return false;
        }
        columns = static_cast<uint32_t>(
            (metadata.imageWidth - metadata.marginX + metadata.spacingX)
            / pitchX);
    }
    if (columns == 0u) {
        result.error = "The tileset declares zero columns.";
        return false;
    }
    if (tileCount == 0u) {
        if (metadata.marginY >= metadata.imageHeight || pitchY == 0u) {
            result.error = "The tileset grid does not fit the selected image.";
            return false;
        }
        const uint32_t rows = static_cast<uint32_t>(
            (metadata.imageHeight - metadata.marginY + metadata.spacingY)
            / pitchY);
        const uint64_t count = static_cast<uint64_t>(columns) * rows;
        if (count > (std::numeric_limits<uint32_t>::max)()) {
            result.error = "The tileset cell count overflows 32 bits.";
            return false;
        }
        tileCount = static_cast<uint32_t>(count);
    }
    if (tileCount == 0u || tileCount > TilemapDocument::kMaxAtlasCells) {
        result.error = "The tileset exceeds the 65,536-cell budget.";
        return false;
    }
    metadata.regions.clear();
    metadata.regions.reserve(tileCount);
    for (uint32_t index = 0u; index < tileCount; ++index) {
        const uint32_t column = index % columns;
        const uint32_t row = index / columns;
        const uint64_t x = static_cast<uint64_t>(metadata.marginX)
            + column * pitchX;
        const uint64_t y = static_cast<uint64_t>(metadata.marginY)
            + row * pitchY;
        if (x + metadata.tileWidth > metadata.imageWidth
            || y + metadata.tileHeight > metadata.imageHeight) {
            result.error = "The tileset grid extends outside the selected image.";
            metadata.regions.clear();
            return false;
        }
        metadata.regions.push_back({
            "tile_" + std::to_string(index),
            static_cast<uint32_t>(x), static_cast<uint32_t>(y),
            metadata.tileWidth, metadata.tileHeight});
    }
    return true;
}

TileAtlasMetadataParseResult parseTiledJson(
    const nlohmann::json& root, uint32_t actualWidth, uint32_t actualHeight)
{
    TileAtlasMetadataParseResult result;
    const bool signature = root.is_object() && root.contains("image")
        && root.contains("tilewidth") && root.contains("tileheight")
        && (root.value("type", std::string{}) == "tileset"
            || root.contains("tilecount") || root.contains("columns"));
    if (!signature) return result;
    result.recognized = true;
    result.metadata.format = TileAtlasMetadataFormat::TiledJson;
    result.metadata.layout = TileAtlasLayout::Grid;
    result.metadata.imagePath = root.at("image").get<std::string>();
    result.metadata.imageWidth = root.value("imagewidth", actualWidth);
    result.metadata.imageHeight = root.value("imageheight", actualHeight);
    result.metadata.tileWidth = root.at("tilewidth").get<uint32_t>();
    result.metadata.tileHeight = root.at("tileheight").get<uint32_t>();
    const uint32_t margin = root.value("margin", 0u);
    const uint32_t spacing = root.value("spacing", 0u);
    result.metadata.marginX = result.metadata.marginY = margin;
    result.metadata.spacingX = result.metadata.spacingY = spacing;
    if (!metadataDimensionsMatch(result, actualWidth, actualHeight)) return result;
    const uint32_t tileCount = root.value("tilecount", 0u);
    const uint32_t columns = root.value("columns", 0u);
    if (!buildGridMetadataRegions(result, tileCount, columns)) return result;
    std::map<uint32_t, std::string> names;
    for (const auto& tile : root.value("tiles", nlohmann::json::array())) {
        if (!tile.is_object() || !tile.contains("id")) continue;
        const uint32_t id = tile.at("id").get<uint32_t>();
        std::string name = tile.value("class", std::string{});
        if (name.empty()) name = tile.value("type", std::string{});
        if (!name.empty()) names[id] = std::move(name);
    }
    for (const auto& [id, name] : names) {
        if (id < result.metadata.regions.size()) {
            result.metadata.regions[id].name = name;
        }
    }
    return result;
}

TileAtlasMetadataParseResult parseTexturePackerJson(
    const nlohmann::json& root, uint32_t actualWidth, uint32_t actualHeight)
{
    TileAtlasMetadataParseResult result;
    const bool signature = root.is_object() && root.contains("frames")
        && root.contains("meta") && root.at("meta").is_object()
        && root.at("meta").contains("image");
    if (!signature) return result;
    result.recognized = true;
    result.metadata.format = TileAtlasMetadataFormat::TexturePackerJson;
    result.metadata.layout = TileAtlasLayout::Regions;
    const auto& meta = root.at("meta");
    result.metadata.imagePath = meta.at("image").get<std::string>();
    if (meta.contains("size") && meta.at("size").is_object()) {
        result.metadata.imageWidth = meta.at("size").value("w", actualWidth);
        result.metadata.imageHeight = meta.at("size").value("h", actualHeight);
    }
    if (!metadataDimensionsMatch(result, actualWidth, actualHeight)) return result;

    const auto appendFrame = [&result](std::string name,
                                       const nlohmann::json& value) {
        if (!result.error.empty()) return;
        if (!value.is_object() || !value.contains("frame")
            || !value.at("frame").is_object()) {
            result.error = "A TexturePacker frame has no rectangle.";
            return;
        }
        if (value.value("rotated", false)) {
            result.error = "Rotated TexturePacker frames are not supported.";
            return;
        }
        if (value.value("trimmed", false)) {
            result.error = "Trimmed TexturePacker frames require pivot restoration and are not supported.";
            return;
        }
        const auto& frame = value.at("frame");
        TileAtlasRegionRequest region;
        region.name = std::move(name);
        region.sourceX = frame.at("x").get<uint32_t>();
        region.sourceY = frame.at("y").get<uint32_t>();
        region.sourceWidth = frame.at("w").get<uint32_t>();
        region.sourceHeight = frame.at("h").get<uint32_t>();
        result.metadata.regions.push_back(std::move(region));
    };
    const auto& frames = root.at("frames");
    if (frames.is_object()) {
        for (auto iterator = frames.begin(); iterator != frames.end(); ++iterator) {
            appendFrame(iterator.key(), iterator.value());
        }
    } else if (frames.is_array()) {
        for (const auto& frame : frames) {
            appendFrame(frame.value("filename", std::string("frame_" +
                std::to_string(result.metadata.regions.size()))), frame);
        }
    } else {
        result.error = "TexturePacker frames must be an object or array.";
    }
    if (result.error.empty() && (result.metadata.regions.empty()
        || result.metadata.regions.size() > TilemapDocument::kMaxAtlasCells)) {
        result.error = "TexturePacker metadata has no frames or exceeds the region budget.";
    }
    return result;
}

TileAtlasMetadataParseResult parseTiledTsx(
    std::string_view text, uint32_t actualWidth, uint32_t actualHeight)
{
    TileAtlasMetadataParseResult result;
    const size_t tilesetAt = text.find("<tileset");
    if (tilesetAt == std::string_view::npos) return result;
    const size_t tilesetEnd = text.find('>', tilesetAt);
    if (tilesetEnd == std::string_view::npos) return result;
    result.recognized = true;
    result.metadata.format = TileAtlasMetadataFormat::TiledTsx;
    result.metadata.layout = TileAtlasLayout::Grid;
    const std::string_view tileset = text.substr(
        tilesetAt, tilesetEnd - tilesetAt + 1u);
    const size_t imageAt = text.find("<image", tilesetEnd);
    const size_t imageEnd = imageAt == std::string_view::npos
        ? std::string_view::npos : text.find('>', imageAt);
    if (imageEnd == std::string_view::npos) {
        result.error = "Tiled image-collection tilesets are not supported.";
        return result;
    }
    const std::string_view image = text.substr(imageAt, imageEnd - imageAt + 1u);
    const auto imageSource = xmlAttribute(image, "source");
    const auto tileWidth = xmlAttribute(tileset, "tilewidth");
    const auto tileHeight = xmlAttribute(tileset, "tileheight");
    if (!imageSource || !tileWidth || !tileHeight
        || !parseUnsigned(*tileWidth, result.metadata.tileWidth)
        || !parseUnsigned(*tileHeight, result.metadata.tileHeight)) {
        result.error = "The Tiled TSX tileset is missing image or tile dimensions.";
        return result;
    }
    result.metadata.imagePath = decodeXmlEntities(*imageSource);
    const auto readOptional = [](std::string_view tag, std::string_view name,
                                 uint32_t& value) {
        const auto attribute = xmlAttribute(tag, name);
        return !attribute || parseUnsigned(*attribute, value);
    };
    uint32_t tileCount = 0u;
    uint32_t columns = 0u;
    uint32_t margin = 0u;
    uint32_t spacing = 0u;
    if (!readOptional(tileset, "tilecount", tileCount)
        || !readOptional(tileset, "columns", columns)
        || !readOptional(tileset, "margin", margin)
        || !readOptional(tileset, "spacing", spacing)
        || !readOptional(image, "width", result.metadata.imageWidth)
        || !readOptional(image, "height", result.metadata.imageHeight)) {
        result.error = "The Tiled TSX tileset contains an invalid number.";
        return result;
    }
    result.metadata.marginX = result.metadata.marginY = margin;
    result.metadata.spacingX = result.metadata.spacingY = spacing;
    if (!metadataDimensionsMatch(result, actualWidth, actualHeight)) return result;
    buildGridMetadataRegions(result, tileCount, columns);
    return result;
}

} // namespace

uint32_t suggestAtlasTileSize(uint32_t imageWidth, uint32_t imageHeight,
                              uint32_t preferredTileSize) noexcept
{
    constexpr uint32_t candidates[] = {16u, 32u, 24u, 48u, 64u, 8u};
    for (uint32_t candidate : candidates) {
        if (imageWidth >= candidate && imageHeight >= candidate
            && imageWidth % candidate == 0u
            && imageHeight % candidate == 0u) {
            return candidate;
        }
    }
    if (preferredTileSize != 0u && imageWidth >= preferredTileSize
        && imageHeight >= preferredTileSize
        && imageWidth % preferredTileSize == 0u
        && imageHeight % preferredTileSize == 0u) {
        return preferredTileSize;
    }
    return std::max(1u, std::min({imageWidth, imageHeight, 16u}));
}

TileAtlasImportPlan planTileAtlasImport(
    const TileAtlasImportRequest& request,
    const std::vector<uint8_t>& bgraPixels)
{
    TileAtlasImportPlan plan;
    plan.folder = TilemapDocument::normalizeAssetFolder(request.folder);
    plan.source.atlasId = request.atlasId;
    plan.source.name = request.name;
    plan.source.sourcePath = request.sourcePath;
    plan.source.imageWidth = request.imageWidth;
    plan.source.imageHeight = request.imageHeight;
    plan.source.tileWidth = request.tileWidth;
    plan.source.tileHeight = request.tileHeight;
    plan.source.marginX = request.marginX;
    plan.source.marginY = request.marginY;
    plan.source.spacingX = request.spacingX;
    plan.source.spacingY = request.spacingY;

    const uint64_t pixelCount = static_cast<uint64_t>(request.imageWidth)
        * request.imageHeight;
    if (request.imageWidth == 0u || request.imageHeight == 0u) {
        plan.error = "No source image is selected.";
        return plan;
    }
    if (pixelCount > kMaxAtlasImagePixels
        || pixelCount > (std::numeric_limits<size_t>::max)() / 4u) {
        plan.error = "The source image exceeds the 64-megapixel budget.";
        return plan;
    }
    if (bgraPixels.size() != static_cast<size_t>(pixelCount) * 4u) {
        plan.error = "The source image does not contain original BGRA8 pixels.";
        return plan;
    }
    const uint64_t horizontalMargins = static_cast<uint64_t>(request.marginX) * 2u;
    const uint64_t verticalMargins = static_cast<uint64_t>(request.marginY) * 2u;
    if (request.tileWidth == 0u || request.tileHeight == 0u
        || horizontalMargins >= request.imageWidth
        || verticalMargins >= request.imageHeight
        || request.tileWidth > request.imageWidth - horizontalMargins
        || request.tileHeight > request.imageHeight - verticalMargins) {
        plan.error = "The slicing grid does not fit inside the image.";
        return plan;
    }

    const uint64_t pitchX = static_cast<uint64_t>(request.tileWidth)
        + request.spacingX;
    const uint64_t pitchY = static_cast<uint64_t>(request.tileHeight)
        + request.spacingY;
    const uint64_t usableWidth = request.imageWidth - horizontalMargins;
    const uint64_t usableHeight = request.imageHeight - verticalMargins;
    plan.source.columns = static_cast<uint32_t>(
        1u + (usableWidth - request.tileWidth) / pitchX);
    plan.source.rows = static_cast<uint32_t>(
        1u + (usableHeight - request.tileHeight) / pitchY);
    const uint64_t cellCount = static_cast<uint64_t>(plan.source.columns)
        * plan.source.rows;
    if (cellCount > TilemapDocument::kMaxAtlasCells) {
        plan.error = "The slicing grid exceeds the 65,536-cell budget.";
        return plan;
    }

    plan.tiles.reserve(static_cast<size_t>(cellCount));
    for (uint32_t sourceIndex = 0u;
         sourceIndex < static_cast<uint32_t>(cellCount); ++sourceIndex) {
        const uint32_t column = sourceIndex % plan.source.columns;
        const uint32_t row = sourceIndex / plan.source.columns;
        const uint32_t x = request.marginX
            + column * (request.tileWidth + request.spacingX);
        const uint32_t y = request.marginY
            + row * (request.tileHeight + request.spacingY);
        if (request.skipTransparent && !cellHasVisiblePixel(
                bgraPixels, request.imageWidth, x, y,
                request.tileWidth, request.tileHeight)) {
            continue;
        }
        if (static_cast<uint64_t>(request.firstTileId) + plan.tiles.size()
            > (std::numeric_limits<uint32_t>::max)()) {
            plan.tiles.clear();
            plan.error = "The imported Tile ID range overflows 32 bits.";
            return plan;
        }
        AtlasTileImport tile;
        tile.tileId = request.firstTileId
            + static_cast<uint32_t>(plan.tiles.size());
        std::ostringstream name;
        name << (request.name.empty() ? "Imported" : request.name)
             << " r" << row << " c" << column;
        tile.name = name.str();
        tile.sourceX = x;
        tile.sourceY = y;
        tile.sourceWidth = request.tileWidth;
        tile.sourceHeight = request.tileHeight;
        tile.previewRgba = averageCellColor(
            bgraPixels, request.imageWidth, x, y,
            request.tileWidth, request.tileHeight);
        plan.tiles.push_back(std::move(tile));
    }
    if (plan.tiles.empty()) {
        plan.error = request.skipTransparent
            ? "Every cell is transparent; disable Skip Empty to import them."
            : "The slicing grid contains no cells.";
    }
    return plan;
}

TileAtlasImportPlan planTileAtlasRegionImport(
    const TileAtlasImportRequest& request,
    const std::vector<TileAtlasRegionRequest>& regions,
    const std::vector<uint8_t>& bgraPixels,
    TileAtlasLayout layout)
{
    TileAtlasImportPlan plan;
    plan.folder = TilemapDocument::normalizeAssetFolder(request.folder);
    plan.source.atlasId = request.atlasId;
    plan.source.name = request.name;
    plan.source.sourcePath = request.sourcePath;
    plan.source.imageWidth = request.imageWidth;
    plan.source.imageHeight = request.imageHeight;
    plan.source.layout = layout;

    const uint64_t pixelCount = static_cast<uint64_t>(request.imageWidth)
        * request.imageHeight;
    if (request.imageWidth == 0u || request.imageHeight == 0u) {
        plan.error = "No source image is selected.";
        return plan;
    }
    if (pixelCount > kMaxAtlasImagePixels
        || pixelCount > (std::numeric_limits<size_t>::max)() / 4u) {
        plan.error = "The source image exceeds the 64-megapixel budget.";
        return plan;
    }
    if (bgraPixels.size() != static_cast<size_t>(pixelCount) * 4u) {
        plan.error = "The source image does not contain original BGRA8 pixels.";
        return plan;
    }
    if (regions.empty()) {
        plan.error = "No source regions are defined.";
        return plan;
    }
    if (regions.size() > TilemapDocument::kMaxAtlasCells) {
        plan.error = "The atlas exceeds the 65,536-region budget.";
        return plan;
    }
    if (layout == TileAtlasLayout::Grid) {
        plan.source.tileWidth = request.tileWidth;
        plan.source.tileHeight = request.tileHeight;
        plan.source.marginX = request.marginX;
        plan.source.marginY = request.marginY;
        plan.source.spacingX = request.spacingX;
        plan.source.spacingY = request.spacingY;
        const uint64_t horizontalMargins =
            static_cast<uint64_t>(request.marginX) * 2u;
        const uint64_t verticalMargins =
            static_cast<uint64_t>(request.marginY) * 2u;
        if (request.tileWidth == 0u || request.tileHeight == 0u
            || horizontalMargins >= request.imageWidth
            || verticalMargins >= request.imageHeight
            || request.tileWidth > request.imageWidth - horizontalMargins
            || request.tileHeight > request.imageHeight - verticalMargins) {
            plan.error = "The metadata grid does not fit inside the image.";
            return plan;
        }
        const uint64_t pitchX = static_cast<uint64_t>(request.tileWidth)
            + request.spacingX;
        const uint64_t pitchY = static_cast<uint64_t>(request.tileHeight)
            + request.spacingY;
        plan.source.columns = static_cast<uint32_t>(1u
            + (request.imageWidth - horizontalMargins - request.tileWidth)
                / pitchX);
        plan.source.rows = static_cast<uint32_t>(1u
            + (request.imageHeight - verticalMargins - request.tileHeight)
                / pitchY);
    }

    plan.tiles.reserve(regions.size());
    for (size_t regionIndex = 0u; regionIndex < regions.size(); ++regionIndex) {
        const TileAtlasRegionRequest& region = regions[regionIndex];
        const uint64_t right = static_cast<uint64_t>(region.sourceX)
            + region.sourceWidth;
        const uint64_t bottom = static_cast<uint64_t>(region.sourceY)
            + region.sourceHeight;
        if (region.sourceWidth == 0u || region.sourceHeight == 0u
            || right > request.imageWidth || bottom > request.imageHeight) {
            plan.tiles.clear();
            plan.error = "A source region extends outside the selected image.";
            return plan;
        }
        if (request.skipTransparent && !cellHasVisiblePixel(
                bgraPixels, request.imageWidth, region.sourceX,
                region.sourceY, region.sourceWidth, region.sourceHeight)) {
            continue;
        }
        if (static_cast<uint64_t>(request.firstTileId) + plan.tiles.size()
            > (std::numeric_limits<uint32_t>::max)()) {
            plan.tiles.clear();
            plan.error = "The imported Tile ID range overflows 32 bits.";
            return plan;
        }
        AtlasTileImport tile;
        tile.tileId = request.firstTileId
            + static_cast<uint32_t>(plan.tiles.size());
        tile.name = region.name.empty()
            ? (request.name.empty() ? "Region " : request.name + " ")
                + std::to_string(regionIndex)
            : region.name;
        tile.sourceX = region.sourceX;
        tile.sourceY = region.sourceY;
        tile.sourceWidth = region.sourceWidth;
        tile.sourceHeight = region.sourceHeight;
        tile.previewRgba = averageCellColor(
            bgraPixels, request.imageWidth, region.sourceX, region.sourceY,
            region.sourceWidth, region.sourceHeight);
        plan.tiles.push_back(std::move(tile));
    }
    if (plan.tiles.empty()) {
        plan.error = request.skipTransparent
            ? "Every region is transparent; disable Skip Empty to import them."
            : "No source regions are defined.";
    }
    return plan;
}

TileAtlasMetadataParseResult parseTileAtlasMetadata(
    std::string_view text, std::string_view extension,
    uint32_t actualImageWidth, uint32_t actualImageHeight)
{
    if (text.size() > 8u * 1024u * 1024u
        || actualImageWidth == 0u || actualImageHeight == 0u) return {};
    const std::string normalizedExtension = lowerAscii(extension);
    const bool tryJson = normalizedExtension == ".json"
        || normalizedExtension == ".tsj"
        || (!text.empty() && text.front() == '{');
    if (tryJson) {
        nlohmann::json root;
        try {
            root = nlohmann::json::parse(text);
        } catch (const std::exception&) {
            return {};
        }
        const bool texturePackerSignature = root.is_object()
            && root.contains("frames") && root.contains("meta");
        const bool tiledSignature = root.is_object() && root.contains("image")
            && root.contains("tilewidth") && root.contains("tileheight");
        try {
            TileAtlasMetadataParseResult result = parseTexturePackerJson(
                root, actualImageWidth, actualImageHeight);
            if (result.recognized) return result;
            return parseTiledJson(root, actualImageWidth, actualImageHeight);
        } catch (const std::exception& exception) {
            TileAtlasMetadataParseResult result;
            result.recognized = texturePackerSignature || tiledSignature;
            result.metadata.format = texturePackerSignature
                ? TileAtlasMetadataFormat::TexturePackerJson
                : (tiledSignature ? TileAtlasMetadataFormat::TiledJson
                                  : TileAtlasMetadataFormat::None);
            if (result.recognized) {
                result.error = std::string(
                    "Atlas metadata contains invalid fields: ")
                    + exception.what();
            }
            return result;
        }
    }
    if (normalizedExtension == ".tsx"
        || text.find("<tileset") != std::string_view::npos) {
        return parseTiledTsx(text, actualImageWidth, actualImageHeight);
    }
    return {};
}

TileAtlasImportPlan planTileAtlasMetadataImport(
    const TileAtlasImportRequest& request,
    const TileAtlasMetadata& metadata,
    const std::vector<uint8_t>& bgraPixels)
{
    if (metadata.format == TileAtlasMetadataFormat::None
        || metadata.regions.empty()) {
        TileAtlasImportPlan plan;
        plan.error = "No recognized atlas metadata is available.";
        return plan;
    }
    if (metadata.imageWidth != request.imageWidth
        || metadata.imageHeight != request.imageHeight) {
        TileAtlasImportPlan plan;
        plan.error = "Metadata image dimensions do not match the selected image.";
        return plan;
    }
    TileAtlasImportRequest resolved = request;
    if (metadata.layout == TileAtlasLayout::Grid) {
        resolved.tileWidth = metadata.tileWidth;
        resolved.tileHeight = metadata.tileHeight;
        resolved.marginX = metadata.marginX;
        resolved.marginY = metadata.marginY;
        resolved.spacingX = metadata.spacingX;
        resolved.spacingY = metadata.spacingY;
    }
    return planTileAtlasRegionImport(
        resolved, metadata.regions, bgraPixels, metadata.layout);
}

} // namespace ayt::ay2d::editor

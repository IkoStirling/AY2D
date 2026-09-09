#pragma once

#include <AY2DEditor/TilemapDocument.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ayt::ay2d::editor {

struct TileAtlasImportRequest {
    uint32_t atlasId = 0u;
    std::string name;
    std::string sourcePath;
    uint32_t imageWidth = 0u;
    uint32_t imageHeight = 0u;
    uint32_t tileWidth = 0u;
    uint32_t tileHeight = 0u;
    uint32_t marginX = 0u;
    uint32_t marginY = 0u;
    uint32_t spacingX = 0u;
    uint32_t spacingY = 0u;
    uint32_t firstTileId = 1u;
    std::string folder = "Tiles";
    bool skipTransparent = true;
};

struct TileAtlasImportPlan {
    TileAtlasSource source;
    std::string folder;
    std::vector<AtlasTileImport> tiles;
    std::string error;

    [[nodiscard]] explicit operator bool() const noexcept {
        return error.empty() && !tiles.empty();
    }
};

struct TileAtlasRegionRequest {
    std::string name;
    uint32_t sourceX = 0u;
    uint32_t sourceY = 0u;
    uint32_t sourceWidth = 0u;
    uint32_t sourceHeight = 0u;

    bool operator==(const TileAtlasRegionRequest&) const = default;
};

enum class TileAtlasMetadataFormat : uint8_t {
    None,
    TiledJson,
    TiledTsx,
    TexturePackerJson,
};

struct TileAtlasMetadata {
    TileAtlasMetadataFormat format = TileAtlasMetadataFormat::None;
    std::string imagePath;
    uint32_t imageWidth = 0u;
    uint32_t imageHeight = 0u;
    TileAtlasLayout layout = TileAtlasLayout::Regions;
    uint32_t tileWidth = 0u;
    uint32_t tileHeight = 0u;
    uint32_t marginX = 0u;
    uint32_t marginY = 0u;
    uint32_t spacingX = 0u;
    uint32_t spacingY = 0u;
    std::vector<TileAtlasRegionRequest> regions;
};

struct TileAtlasMetadataParseResult {
    bool recognized = false;
    TileAtlasMetadata metadata;
    std::string error;

    [[nodiscard]] explicit operator bool() const noexcept {
        return recognized && error.empty() && !metadata.regions.empty();
    }
};

// Returns a conservative editable proposal; it never commits authoring data.
[[nodiscard]] uint32_t suggestAtlasTileSize(
    uint32_t imageWidth, uint32_t imageHeight,
    uint32_t preferredTileSize = 0u) noexcept;

// `bgraPixels` must contain the original, non-resized BGRA8 source image.
// The returned plan is self-contained and can be atomically passed to
// TilemapEditorModel::importTileAtlas after document-specific ID validation.
[[nodiscard]] TileAtlasImportPlan planTileAtlasImport(
    const TileAtlasImportRequest& request,
    const std::vector<uint8_t>& bgraPixels);

// Plans explicit source rectangles. Region layout is the normal free-slice
// mode; Grid is used by authoritative metadata that also supplies a grid.
[[nodiscard]] TileAtlasImportPlan planTileAtlasRegionImport(
    const TileAtlasImportRequest& request,
    const std::vector<TileAtlasRegionRequest>& regions,
    const std::vector<uint8_t>& bgraPixels,
    TileAtlasLayout layout = TileAtlasLayout::Regions);

// Parses text only. The host remains responsible for bounded sibling-file
// discovery and for verifying the metadata image name against the chosen PNG.
[[nodiscard]] TileAtlasMetadataParseResult parseTileAtlasMetadata(
    std::string_view text, std::string_view extension,
    uint32_t actualImageWidth, uint32_t actualImageHeight);

[[nodiscard]] TileAtlasImportPlan planTileAtlasMetadataImport(
    const TileAtlasImportRequest& request,
    const TileAtlasMetadata& metadata,
    const std::vector<uint8_t>& bgraPixels);

} // namespace ayt::ay2d::editor

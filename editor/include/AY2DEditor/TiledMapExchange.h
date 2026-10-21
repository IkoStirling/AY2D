#pragma once

#include <AY2DEditor/TilemapDocument.h>

#include <string>
#include <vector>

namespace ayt::ay2d::editor {

struct TiledMapExchangeReport {
    std::vector<std::string> warnings;
};

/**
 * Import an orthogonal Tiled JSON map into an authoring document.
 * Accepts integer arrays, CSV, and Base64 layer data (raw, zlib, gzip),
 * including nonnegative infinite chunks. External TSX tile class, AY tile ID,
 * collision flags, object-group fallback, and animation are imported.
 * Inline, external JSON, and TSX image-collection tilesets are supported;
 * their per-tile images become Regions atlas sources. Sparse local IDs are
 * accepted, but references to undefined collection tiles are rejected.
 * On failure, destination is unchanged and error describes the rejection.
 * Per-cell Tiled flip flags are currently dropped with a warning.
 */
bool importTiledMapDocument(const std::string& path,
                            TilemapDocument& destination,
                            TiledMapExchangeReport* report = nullptr,
                            std::string* error = nullptr);

/**
 * Export supported authoring fields as finite Tiled JSON array layers.
 * Regions atlas tiles become one image-collection tileset with normalized
 * local IDs and source rectangles; Grid atlases remain grid tilesets.
 */
bool exportTiledMapDocument(const TilemapDocument& source,
                            const std::string& path,
                            TiledMapExchangeReport* report = nullptr,
                            std::string* error = nullptr);

} // namespace ayt::ay2d::editor

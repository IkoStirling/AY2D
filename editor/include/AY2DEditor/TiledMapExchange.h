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
 * On failure, destination is unchanged and error describes the rejection.
 * Per-cell Tiled flip flags are currently dropped with a warning.
 */
bool importTiledMapDocument(const std::string& path,
                            TilemapDocument& destination,
                            TiledMapExchangeReport* report = nullptr,
                            std::string* error = nullptr);

/** Export supported authoring fields as finite Tiled JSON array layers. */
bool exportTiledMapDocument(const TilemapDocument& source,
                            const std::string& path,
                            TiledMapExchangeReport* report = nullptr,
                            std::string* error = nullptr);

} // namespace ayt::ay2d::editor

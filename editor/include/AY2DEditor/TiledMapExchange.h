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
 * Explicit AY IDs are preserved. Implicit IDs use their GID when available
 * and a distinct generated ID when a tileset explicitly owns that ID.
 * Inline, external JSON, and TSX image-collection tilesets are supported;
 * their per-tile images become Regions atlas sources. Sparse local IDs are
 * accepted, but references to undefined collection tiles are rejected.
 * AY editor Terrain/Stamp definitions and per-layer terrain provenance are
 * restored from versioned custom properties when present. Native Tiled Wang
 * Sets are not treated as AY neighbor-mask rules.
 * On failure, destination is unchanged and error describes the rejection.
 * Per-cell Tiled transform flags, including a retained bit 29 from a prior
 * hexagonal orientation, are dropped with a warning.
 */
bool importTiledMapDocument(const std::string& path,
                            TilemapDocument& destination,
                            TiledMapExchangeReport* report = nullptr,
                            std::string* error = nullptr);

/**
 * Add a standalone TSX/JSON Tiled tileset to an existing authoring map.
 * Grid and image-collection assets, collision flags and animations are merged
 * as one set. Occupied atlas/tile IDs are remapped with animation references;
 * existing map cells and authoring definitions stay unchanged. On failure the
 * destination is unchanged.
 */
bool importTiledTilesetAssets(const std::string& path,
                              TilemapDocument& destination,
                              TiledMapExchangeReport* report = nullptr,
                              std::string* error = nullptr);

/**
 * Export supported authoring fields as finite Tiled JSON array layers.
 * Regions atlas tiles become one image-collection tileset with normalized
 * local IDs and source rectangles; Grid atlases remain grid tilesets.
 * Image paths are relative to the export map when possible; cross-volume
 * sources keep an absolute path so the exported map remains importable.
 * AY Terrain/Stamp authoring data is retained in versioned custom map and
 * layer properties while ordinary Tiled tile arrays show resolved art.
 */
bool exportTiledMapDocument(const TilemapDocument& source,
                            const std::string& path,
                            TiledMapExchangeReport* report = nullptr,
                            std::string* error = nullptr);

} // namespace ayt::ay2d::editor

#pragma once
// AY2D/SpriteSheet.h — P3H.1 in-AY2D SpriteSheet thin wrapper.
//
// design.md §13.18 (P3H.1 changelog) + §3 / §5.5:
// `SpriteSheet` is the in-AY2D value type that pairs an
// `AtlasDesc` (the L2 metadata, design.md §5.5) with a
// `texturePath` string. It is the consumer-facing "atlas +
// material reference" for standalone CPU tools. The production
// AYEntity SpriteRenderSystem uses SpriteComponent and its own
// resource-to-DrawItem path; it does not consume SpriteSheet.
//
// Per §13.PF C4 reshape: the type is a thin wrapper, NOT
// a re-implementation of `AtlasDesc` / `AYTileSamplerUV`.
// All UV math delegates to the existing `tileUV()`
// helper (gutter + half-texel per §5.1 / §5.2 / L-7 / L-8);
// SpriteSheet adds the texture path + a `uvRect(tileId)`
// accessor that adapts the `TileUV` 4-float struct into
// the engine's `FRectangle` shape that `Sprite::sourceRect`
// already uses.
//
// L-3 lock: no `bgfx::TextureHandle` here — only a path string.
// A caller integrating this CPU value with rendering must resolve
// the path through the resource/renderer ownership boundary.
//
// Header-only: no .cpp. Adding a .cpp is a future-only move
// (e.g. SIMD bulk UV bake for a sprite-bake tool).

#include <cstdint>
#include <string>

#include "AYMath/MathTypes.h"

#include "AY2D/AtlasDesc.h"
#include "AY2D/TileSamplerUV.h"

namespace ayt::ay2d {

// In-AY2D sprite sheet: an atlas + a path. The path is the
// `.ayatlas`-or-equivalent on-disk artifact. This is a
// copyable value, but not trivially copyable because it contains
// std::string. Do not serialize or copy it as raw bytes.
struct SpriteSheet {
    // The atlas metadata. POD; mirrors `AtlasDesc` exactly so
    // callers can read either interchangeably.
    AtlasDesc atlas;

    // The texture path (`.ayatlas` equivalent). Empty string
    // means "no path set"; callers must supply a valid resource
    // path before attempting to load a texture.
    std::string texturePath;

    // Per-tile UV as an `FRectangle` (engine convention used
    // by `Sprite::sourceRectU0/V0/U1/V1`). Delegates to
    // `AYTileSamplerUV::tileUV` so gutter + half-texel
    // (§5.1 / §5.2) are applied identically to a Tilemap /
    // Sprite query. Out-of-range tile id yields a degenerate
    // rect (all zeros) — caller is responsible for validating
    // `tileId` against `atlas.tilesPerRow * atlas.tilesPerColumn`.
    [[nodiscard]] ayt::math::FRectangle uvRect(uint32_t tileId) const noexcept {
        const TileUV uv = tileUV(tileId, atlas);
        return ayt::math::FRectangle{uv.uMin, uv.vMin, uv.uMax, uv.vMax};
    }
};

} // namespace ayt::ay2d

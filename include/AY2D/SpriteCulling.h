#pragma once
// AY2D/SpriteCulling.h — Phase 3F sprite scene builder public surface.
//
// design.md §17.1 + §17.3: free function `buildSpriteScene` lives
// in `src/AYSpriteCulling.cpp`. The header surfaces only the
// declaration + the helper `WorldAabb` (which is in
// `AY2D/WorldAabb.h` to keep header-only inclusion on the camera
// side). The function signature is locked (R-3F.3): it walks
// `sprites`, AABB- and layer-mask-culls against `camera`,
// stable-sorts the survivors by `packedSortKey`, and emits
// `SpriteDrawCmd` into `out`.
//
// `out` is cleared before the build (so repeated calls do not
// accumulate stale entries). The helper reserves output after
// collecting and sorting visible indices. Allocation failure
// propagates as std::bad_alloc with `out` still empty.

#include <cstdint>
#include <vector>

#include "AY2D/OrthographicCamera.h"
#include "AY2D/Sprite.h"
#include "AY2D/SpriteDrawCmd.h"

namespace ayt::ay2d {

// design.md §17.3 algorithm:
//   1. WorldAabb(camera) → rect.
//   2. Pre-cull (AABB + layerMask), collect survivor indices.
//   3. std::stable_sort by Sprite::packedSortKey().
//   4. Emit one SpriteDrawCmd per survivor.
//
// All inputs/outputs are in-AY2D types. This is a standalone CPU
// helper. The production AYEntity SpriteRenderSystem currently
// builds renderer DrawItems directly from SpriteComponent.
void buildSpriteScene(const std::vector<Sprite>&  sprites,
                      const OrthographicCamera&   camera,
                      std::vector<SpriteDrawCmd>& out);

} // namespace ayt::ay2d

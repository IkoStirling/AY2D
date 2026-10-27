#pragma once

#include <AY2D/ParametricSpriteRig2D.h>

#include <string>
#include <string_view>

namespace ayt::ay2d {

/// Decode bounded AliyatPuppet2D authoring JSON (versions 1–6) into a
/// candidate rig. Failure preserves the caller's rig and reports why.
/// This runtime-safe codec does not read files or acquire texture resources.
[[nodiscard]] bool decodeParametricSpriteDocument2D(
    std::string_view bytes, ParametricSpriteRig2D& rig, std::string& error);

} // namespace ayt::ay2d

#pragma once

#include <AY2D/SpriteClip2D.h>

#include <string>
#include <string_view>

namespace ayt::ay2d::editor {

/// Decode the version-1 loose sprite-clip document. Failure preserves out.
/// A document may describe atlas pages anywhere beneath the host's asset root;
/// the host still owns texture loading and path-to-resource resolution.
[[nodiscard]] bool decodeSpriteClipDocument2D(
    std::string_view json, SpriteClipSet2D& out,
    std::string* error = nullptr);

/// Write a validated set in the same canonical schema. Failure preserves out.
[[nodiscard]] bool encodeSpriteClipDocument2D(
    const SpriteClipSet2D& set, std::string& out,
    std::string* error = nullptr);

} // namespace ayt::ay2d::editor

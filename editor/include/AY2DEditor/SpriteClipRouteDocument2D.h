#pragma once

#include <AY2D/SpriteClipMap2D.h>

#include <string>
#include <string_view>
#include <vector>

namespace ayt::ay2d::editor {

struct SpriteClipRouteDocumentData2D {
    /// Empty for legacy version 1; version 2 binds a canonical .spc path.
    std::string clipDocument;
    std::vector<SpriteClipRoute2D> routes;
};

/// Parse version 1 or bound version 2 route data without a live clip set.
/// The caller must still validate route names against the referenced set.
/// Failure leaves out unchanged.
[[nodiscard]] bool parseSpriteClipRouteDocument2D(
    std::string_view json, SpriteClipRouteDocumentData2D& out,
    std::string* error = nullptr);

/// Decode a bounded version-1 action/facing route document against an
/// immutable clip set. Unknown fields, directions, duplicate routes and
/// absent clips fail without replacing out. Game code owns action semantics.
[[nodiscard]] bool decodeSpriteClipRouteDocument2D(
    std::string_view json, const SpriteClipSet2D& clips,
    SpriteClipMap2D& out, std::string* error = nullptr);

/// Write validated routes in stable action/facing order. The caller owns the
/// routes; this codec does not infer them from clip names or frame art.
[[nodiscard]] bool encodeSpriteClipRouteDocument2D(
    const std::vector<SpriteClipRoute2D>& routes,
    const SpriteClipSet2D& clips, std::string& out,
    std::string* error = nullptr);

/// Write version 2 with an explicit asset-root-relative .spc dependency.
[[nodiscard]] bool encodeBoundSpriteClipRouteDocument2D(
    const std::vector<SpriteClipRoute2D>& routes,
    const SpriteClipSet2D& clips, std::string_view clipDocument,
    std::string& out, std::string* error = nullptr);

} // namespace ayt::ay2d::editor

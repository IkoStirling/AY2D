#include <AY2DEditor/SpriteClipRouteDocument2D.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <exception>
#include <stdexcept>

namespace ayt::ay2d::editor {
namespace {
using Json = nlohmann::json;
constexpr std::size_t kMaxBytes = 256u * 1024u;
constexpr std::array<std::string_view, 9> kFacingNames{
    "any", "north", "northEast", "east", "southEast", "south",
    "southWest", "west", "northWest"};

bool exactKeys(const Json& object,
               std::initializer_list<std::string_view> allowed) {
    if (!object.is_object()) return false;
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (std::find(allowed.begin(), allowed.end(), it.key()) == allowed.end())
            return false;
    }
    return true;
}

bool reject(std::string* error, std::string reason) {
    if (error) *error = std::move(reason);
    return false;
}

std::string_view facingName(SpriteFacing2D facing) {
    const auto index = static_cast<std::size_t>(facing);
    if (index >= kFacingNames.size()) throw std::invalid_argument("invalid facing");
    return kFacingNames[index];
}

SpriteFacing2D parseFacing(const std::string& name) {
    const auto found = std::find(kFacingNames.begin(), kFacingNames.end(), name);
    if (found == kFacingNames.end()) throw std::invalid_argument("unknown facing");
    return static_cast<SpriteFacing2D>(found - kFacingNames.begin());
}

bool validClipDocument(std::string_view path) {
    if (path.empty() || path.size() > 1024 || path.front() == '/' ||
        !path.ends_with(".spc")) return false;
    std::size_t begin = 0;
    while (begin < path.size()) {
        const auto end = path.find('/', begin);
        const auto part = path.substr(begin, end == std::string_view::npos
            ? path.size() - begin : end - begin);
        if (part.empty() || part == "." || part == "..") return false;
        for (const unsigned char c : part)
            if (c < 32 || c == 127 || c == '\\' || c == ':') return false;
        if (end == std::string_view::npos) break;
        begin = end + 1;
    }
    return true;
}

bool encodeRoutes(const std::vector<SpriteClipRoute2D>& routes,
                  const SpriteClipSet2D& clips,
                  std::string_view clipDocument, bool bound,
                  std::string& out, std::string* error) {
    try {
        if (bound && !validClipDocument(clipDocument))
            return reject(error, "invalid clip document path");
        SpriteClipMap2D checked;
        if (!checked.configure(clips, routes, error)) return false;
        std::vector<SpriteClipRoute2D> ordered = routes;
        std::sort(ordered.begin(), ordered.end(),
            [](const SpriteClipRoute2D& left, const SpriteClipRoute2D& right) {
                if (left.action != right.action) return left.action < right.action;
                return left.facing < right.facing;
            });
        Json root = { {"format", "AliyatSpriteClipRoutes2D"},
                      {"version", bound ? 2 : 1}, {"routes", Json::array()} };
        if (bound) root["clipDocument"] = clipDocument;
        for (const auto& route : ordered)
            root["routes"].push_back({
                {"action", route.action},
                {"facing", facingName(route.facing)},
                {"clip", route.clipName},
                {"mirrorX", route.mirrorX}});
        std::string candidate = root.dump(2);
        if (candidate.size() > kMaxBytes)
            return reject(error, "encoded route document exceeds 256 KiB");
        out = std::move(candidate);
        if (error) error->clear();
        return true;
    } catch (const std::exception& failure) {
        return reject(error, failure.what());
    }
}
} // namespace

bool parseSpriteClipRouteDocument2D(
    std::string_view text, SpriteClipRouteDocumentData2D& out,
    std::string* error) {
    if (text.empty() || text.size() > kMaxBytes)
        return reject(error, "route document exceeds 256 KiB");
    try {
        const Json root = Json::parse(text.begin(), text.end());
        if (!root.is_object() ||
            root.at("format") != "AliyatSpriteClipRoutes2D" ||
            !root.at("version").is_number_integer() ||
            !root.at("routes").is_array() ||
            root.at("routes").empty() || root.at("routes").size() > 512)
            return reject(error, "invalid route document header or route budget");
        const int version = root.at("version").get<int>();
        if (version != 1 && version != 2)
            return reject(error, "unsupported route document version");
        if (!exactKeys(root, version == 1
                ? std::initializer_list<std::string_view>{"format", "version", "routes"}
                : std::initializer_list<std::string_view>{"format", "version", "clipDocument", "routes"}))
            return reject(error, "unknown route document field");
        SpriteClipRouteDocumentData2D candidate;
        if (version == 2) {
            if (!root.at("clipDocument").is_string())
                return reject(error, "invalid clip document path");
            candidate.clipDocument = root.at("clipDocument").get<std::string>();
            if (!validClipDocument(candidate.clipDocument))
                return reject(error, "invalid clip document path");
        }
        candidate.routes.reserve(root.at("routes").size());
        for (const auto& value : root.at("routes")) {
            if (!exactKeys(value, {"action", "facing", "clip", "mirrorX"}) ||
                !value.at("action").is_string() ||
                !value.at("facing").is_string() ||
                !value.at("clip").is_string() ||
                !value.at("mirrorX").is_boolean())
                return reject(error, "invalid route fields");
            candidate.routes.push_back({value.at("action").get<std::string>(),
                parseFacing(value.at("facing").get<std::string>()),
                value.at("clip").get<std::string>(),
                value.at("mirrorX").get<bool>()});
        }
        out = std::move(candidate);
        if (error) error->clear();
        return true;
    } catch (const std::exception& failure) {
        return reject(error, failure.what());
    }
}

bool decodeSpriteClipRouteDocument2D(
    std::string_view text, const SpriteClipSet2D& clips,
    SpriteClipMap2D& out, std::string* error) {
    SpriteClipRouteDocumentData2D parsed;
    if (!parseSpriteClipRouteDocument2D(text, parsed, error)) return false;
    SpriteClipMap2D candidate;
    if (!candidate.configure(clips, std::move(parsed.routes), error)) return false;
    out = std::move(candidate);
    if (error) error->clear();
    return true;
}

bool encodeSpriteClipRouteDocument2D(
    const std::vector<SpriteClipRoute2D>& routes,
    const SpriteClipSet2D& clips, std::string& out, std::string* error) {
    return encodeRoutes(routes, clips, {}, false, out, error);
}

bool encodeBoundSpriteClipRouteDocument2D(
    const std::vector<SpriteClipRoute2D>& routes,
    const SpriteClipSet2D& clips, std::string_view clipDocument,
    std::string& out, std::string* error) {
    return encodeRoutes(routes, clips, clipDocument, true, out, error);
}

} // namespace ayt::ay2d::editor

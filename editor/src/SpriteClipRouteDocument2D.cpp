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
} // namespace

bool decodeSpriteClipRouteDocument2D(
    std::string_view text, const SpriteClipSet2D& clips,
    SpriteClipMap2D& out, std::string* error) {
    if (text.empty() || text.size() > kMaxBytes)
        return reject(error, "route document exceeds 256 KiB");
    try {
        const Json root = Json::parse(text.begin(), text.end());
        if (!exactKeys(root, {"format", "version", "routes"}) ||
            root.at("format") != "AliyatSpriteClipRoutes2D" ||
            !root.at("version").is_number_integer() ||
            root.at("version") != 1 ||
            !root.at("routes").is_array() ||
            root.at("routes").empty() || root.at("routes").size() > 512)
            return reject(error, "invalid route document header or route budget");
        std::vector<SpriteClipRoute2D> routes;
        routes.reserve(root.at("routes").size());
        for (const auto& value : root.at("routes")) {
            if (!exactKeys(value, {"action", "facing", "clip", "mirrorX"}) ||
                !value.at("action").is_string() ||
                !value.at("facing").is_string() ||
                !value.at("clip").is_string() ||
                !value.at("mirrorX").is_boolean())
                return reject(error, "invalid route fields");
            routes.push_back({value.at("action").get<std::string>(),
                parseFacing(value.at("facing").get<std::string>()),
                value.at("clip").get<std::string>(),
                value.at("mirrorX").get<bool>()});
        }
        SpriteClipMap2D candidate;
        if (!candidate.configure(clips, std::move(routes), error)) return false;
        out = std::move(candidate);
        if (error) error->clear();
        return true;
    } catch (const std::exception& failure) {
        return reject(error, failure.what());
    }
}

bool encodeSpriteClipRouteDocument2D(
    const std::vector<SpriteClipRoute2D>& routes,
    const SpriteClipSet2D& clips, std::string& out, std::string* error) {
    try {
        SpriteClipMap2D checked;
        if (!checked.configure(clips, routes, error)) return false;
        std::vector<SpriteClipRoute2D> ordered = routes;
        std::sort(ordered.begin(), ordered.end(),
            [](const SpriteClipRoute2D& left, const SpriteClipRoute2D& right) {
                if (left.action != right.action) return left.action < right.action;
                return left.facing < right.facing;
            });
        Json root = { {"format", "AliyatSpriteClipRoutes2D"},
                      {"version", 1}, {"routes", Json::array()} };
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

} // namespace ayt::ay2d::editor

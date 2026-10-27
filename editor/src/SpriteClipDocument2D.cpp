#include <AY2DEditor/SpriteClipDocument2D.h>

#include <nlohmann/json.hpp>

#include <array>
#include <cstdint>
#include <exception>
#include <limits>
#include <stdexcept>
#include <string>

namespace ayt::ay2d::editor {
namespace {
using Json = nlohmann::json;

std::uint32_t readUnsigned(const Json& value) {
    if (!value.is_number_integer()) throw std::invalid_argument("expected unsigned integer");
    if (value.is_number_unsigned()) {
        const auto number = value.get<std::uint64_t>();
        if (number > (std::numeric_limits<std::uint32_t>::max)())
            throw std::out_of_range("unsigned integer exceeds uint32");
        return static_cast<std::uint32_t>(number);
    }
    const auto number = value.get<std::int64_t>();
    if (number < 0 || number > (std::numeric_limits<std::uint32_t>::max)())
        throw std::out_of_range("unsigned integer exceeds uint32");
    return static_cast<std::uint32_t>(number);
}

std::int32_t readSigned(const Json& value) {
    if (!value.is_number_integer()) throw std::invalid_argument("expected signed integer");
    if (value.is_number_unsigned()) {
        const auto number = value.get<std::uint64_t>();
        if (number > (std::numeric_limits<std::int32_t>::max)())
            throw std::out_of_range("signed integer exceeds int32");
        return static_cast<std::int32_t>(number);
    }
    const auto number = value.get<std::int64_t>();
    if (number < (std::numeric_limits<std::int32_t>::min)() ||
        number > (std::numeric_limits<std::int32_t>::max)())
        throw std::out_of_range("signed integer exceeds int32");
    return static_cast<std::int32_t>(number);
}

template<std::size_t N>
std::array<std::uint32_t, N> readUnsignedArray(const Json& object,
                                                const char* key) {
    const auto& values = object.at(key);
    if (!values.is_array() || values.size() != N)
        throw std::invalid_argument("invalid unsigned array shape");
    std::array<std::uint32_t, N> result{};
    for (std::size_t i = 0; i < N; ++i) result[i] = readUnsigned(values[i]);
    return result;
}

template<std::size_t N>
std::array<std::int32_t, N> readSignedArray(const Json& object,
                                            const char* key) {
    const auto& values = object.at(key);
    if (!values.is_array() || values.size() != N)
        throw std::invalid_argument("invalid signed array shape");
    std::array<std::int32_t, N> result{};
    for (std::size_t i = 0; i < N; ++i) result[i] = readSigned(values[i]);
    return result;
}

bool exactKeys(const Json& object,
               std::initializer_list<std::string_view> allowed) {
    if (!object.is_object()) return false;
    for (auto it = object.begin(); it != object.end(); ++it) {
        bool found = false;
        for (const auto key : allowed) {
            if (it.key() == key) { found = true; break; }
        }
        if (!found) return false;
    }
    return true;
}

bool reject(std::string* error, const std::string& reason) {
    if (error) *error = reason;
    return false;
}

} // namespace

bool decodeSpriteClipDocument2D(std::string_view text,
                                SpriteClipSet2D& out,
                                std::string* error) {
    if (text.empty() || text.size() > 8u * 1024u * 1024u)
        return reject(error, "sprite clip document size exceeds 8 MiB");
    try {
        const Json root = Json::parse(text.begin(), text.end());
        if (!exactKeys(root, {"format", "version", "pages", "clips"}) ||
            root.at("format") != "AliyatSpriteClips2D" ||
            !root.at("version").is_number_integer() ||
            readUnsigned(root.at("version")) != 1 ||
            !root.at("pages").is_array() ||
            !root.at("clips").is_array())
            return reject(error, "invalid sprite clip document header");
        SpriteClipSet2D candidate;
        if (root.at("pages").size() > 64 || root.at("clips").size() > 256)
            return reject(error, "sprite clip document item budget exceeded");
        for (const auto& value : root.at("pages")) {
            if (!exactKeys(value, {"texture", "width", "height"}))
                return reject(error, "invalid atlas page fields");
            candidate.pages.push_back({value.at("texture").get<std::string>(),
                readUnsigned(value.at("width")),
                readUnsigned(value.at("height"))});
        }
        for (const auto& value : root.at("clips")) {
            if (!exactKeys(value, {"name", "loop", "frames"}) ||
                !value.at("frames").is_array() ||
                value.at("frames").size() > 4096)
                return reject(error, "invalid clip fields or frame budget");
            SpriteClip2D clip;
            clip.name = value.at("name").get<std::string>();
            clip.loop = value.at("loop").get<bool>();
            for (const auto& frameValue : value.at("frames")) {
                if (!exactKeys(frameValue, {"page", "rect", "canvas", "trim",
                                            "pivot", "durationMs", "cues", "sockets"}))
                    return reject(error, "invalid frame fields");
                SpriteClipFrame2D frame;
                frame.page = readUnsigned(frameValue.at("page"));
                const auto rect = readUnsignedArray<4>(frameValue, "rect");
                const auto canvas = readUnsignedArray<2>(frameValue, "canvas");
                const auto trim = readUnsignedArray<2>(frameValue, "trim");
                const auto pivot = readSignedArray<2>(frameValue, "pivot");
                frame.x = rect[0]; frame.y = rect[1];
                frame.width = rect[2]; frame.height = rect[3];
                frame.canvasWidth = canvas[0]; frame.canvasHeight = canvas[1];
                frame.trimX = trim[0]; frame.trimY = trim[1];
                frame.pivotX = pivot[0]; frame.pivotY = pivot[1];
                frame.durationMs = readUnsigned(frameValue.at("durationMs"));
                if (frameValue.contains("cues")) {
                    const auto& cues = frameValue.at("cues");
                    if (!cues.is_array() || cues.size() > 16)
                        return reject(error, "invalid frame cues");
                    frame.cues = cues.get<std::vector<std::string>>();
                }
                if (frameValue.contains("sockets")) {
                    const auto& sockets = frameValue.at("sockets");
                    if (!sockets.is_object() || sockets.size() > 16)
                        return reject(error, "invalid frame sockets");
                    for (auto it = sockets.begin(); it != sockets.end(); ++it) {
                        Json wrapper = {{"xy", it.value()}};
                        const auto xy = readSignedArray<2>(wrapper, "xy");
                        frame.sockets.push_back({it.key(), xy[0], xy[1]});
                    }
                }
                clip.frames.push_back(std::move(frame));
            }
            candidate.clips.push_back(std::move(clip));
        }
        if (!candidate.validate(error)) return false;
        out = std::move(candidate);
        if (error) error->clear();
        return true;
    } catch (const std::exception& exception) {
        return reject(error, exception.what());
    }
}

bool encodeSpriteClipDocument2D(const SpriteClipSet2D& set,
                                std::string& out, std::string* error) {
    if (!set.validate(error)) return false;
    try {
        Json root = {{"format", "AliyatSpriteClips2D"}, {"version", 1},
                     {"pages", Json::array()}, {"clips", Json::array()}};
        for (const auto& page : set.pages)
            root["pages"].push_back({{"texture", page.texturePath},
                                     {"width", page.width},
                                     {"height", page.height}});
        for (const auto& clip : set.clips) {
            Json clipValue = {{"name", clip.name}, {"loop", clip.loop},
                              {"frames", Json::array()}};
            for (const auto& frame : clip.frames) {
                Json frameValue = {
                    {"page", frame.page},
                    {"rect", {frame.x, frame.y, frame.width, frame.height}},
                    {"canvas", {frame.canvasWidth, frame.canvasHeight}},
                    {"trim", {frame.trimX, frame.trimY}},
                    {"pivot", {frame.pivotX, frame.pivotY}},
                    {"durationMs", frame.durationMs}};
                if (!frame.cues.empty()) frameValue["cues"] = frame.cues;
                if (!frame.sockets.empty()) {
                    frameValue["sockets"] = Json::object();
                    for (const auto& socket : frame.sockets)
                        frameValue["sockets"][socket.name] = {socket.x, socket.y};
                }
                clipValue["frames"].push_back(std::move(frameValue));
            }
            root["clips"].push_back(std::move(clipValue));
        }
        std::string candidate = root.dump(2);
        if (candidate.size() > 8u * 1024u * 1024u)
            return reject(error, "encoded sprite clip document exceeds 8 MiB");
        out = std::move(candidate);
        if (error) error->clear();
        return true;
    } catch (const std::exception& exception) {
        return reject(error, exception.what());
    }
}

} // namespace ayt::ay2d::editor

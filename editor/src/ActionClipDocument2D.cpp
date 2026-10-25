#include <AY2DEditor/ActionClipDocument2D.h>

#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace ayt::ay2d::editor {
namespace {

using Json = nlohmann::json;

ActionBox2D parseBox(const Json& value) {
    if (!value.is_array() || value.size() != 4) throw std::runtime_error("box must have four numbers");
    return {value.at(0).get<float>(), value.at(1).get<float>(),
            value.at(2).get<float>(), value.at(3).get<float>()};
}

Json boxJson(const ActionBox2D& box) {
    return Json::array({box.minX, box.minY, box.maxX, box.maxY});
}

} // namespace

bool loadActionClipDocument2D(const std::string& json, ActionLibrary2D& library,
                              std::string& error) {
    try {
        if (json.size() > 4 * 1024 * 1024) throw std::runtime_error("document exceeds 4 MiB");
        const Json root = Json::parse(json);
        if (root.at("version").get<int>() != 1) throw std::runtime_error("unsupported version");
        ActionLibrary2D parsed;
        const auto& clips = root.at("clips");
        if (!clips.is_array() || clips.size() > 64) throw std::runtime_error("invalid clips array");
        for (const auto& clipJson : clips) {
            ActionClip2D clip;
            clip.name = clipJson.at("name").get<std::string>();
            clip.loop = clipJson.value("loop", false);
            const auto& frames = clipJson.at("frames");
            if (!frames.is_array() || frames.size() > 256) throw std::runtime_error("invalid frames array");
            for (const auto& frameJson : frames) {
                ActionFrame2D frame;
                frame.uv = parseBox(frameJson.at("uv"));
                frame.durationTicks = frameJson.at("ticks").get<std::uint32_t>();
                frame.invulnerable = frameJson.value("invulnerable", false);
                frame.cancelable = frameJson.value("cancelable", false);
                frame.resetHitsOnEnter = frameJson.value("resetHitsOnEnter", false);
                if (frameJson.contains("motion")) {
                    const auto& motion = frameJson.at("motion");
                    if (!motion.is_array() || motion.size() != 2)
                        throw std::runtime_error("motion must have two numbers");
                    frame.motionX = motion.at(0).get<float>();
                    frame.motionY = motion.at(1).get<float>();
                }
                frame.enterEvents = frameJson.value("events", std::vector<std::uint32_t>{});
                for (const auto& box : frameJson.value("hitBoxes", Json::array())) {
                    frame.hitBoxes.push_back(parseBox(box));
                }
                for (const auto& box : frameJson.value("hurtBoxes", Json::array())) {
                    frame.hurtBoxes.push_back(parseBox(box));
                }
                clip.frames.push_back(std::move(frame));
            }
            parsed.clips.push_back(std::move(clip));
        }
        if (!parsed.valid()) throw std::runtime_error("invalid action library content");
        library = std::move(parsed);
        error.clear();
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool saveActionClipDocument2D(const ActionLibrary2D& library, std::string& json,
                              std::string& error) {
    if (!library.valid()) {
        error = "invalid action library content";
        return false;
    }
    Json root = {{"version", 1}, {"clips", Json::array()}};
    for (const auto& clip : library.clips) {
        Json clipJson = {{"name", clip.name}, {"loop", clip.loop}, {"frames", Json::array()}};
        for (const auto& frame : clip.frames) {
            Json frameJson = {{"uv", boxJson(frame.uv)},
                {"ticks", frame.durationTicks}, {"events", frame.enterEvents},
                {"invulnerable", frame.invulnerable}, {"cancelable", frame.cancelable},
                {"hitBoxes", Json::array()}, {"hurtBoxes", Json::array()}};
            for (const auto& box : frame.hitBoxes) frameJson["hitBoxes"].push_back(boxJson(box));
            for (const auto& box : frame.hurtBoxes) frameJson["hurtBoxes"].push_back(boxJson(box));
            if (frame.motionX != 0.0f || frame.motionY != 0.0f)
                frameJson["motion"] = Json::array({frame.motionX, frame.motionY});
            if (frame.resetHitsOnEnter)
                frameJson["resetHitsOnEnter"] = true;
            clipJson["frames"].push_back(std::move(frameJson));
        }
        root["clips"].push_back(std::move(clipJson));
    }
    json = root.dump(2);
    error.clear();
    return true;
}

} // namespace ayt::ay2d::editor

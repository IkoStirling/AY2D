#include <AY2DEditor/ParametricSpriteDocument2D.h>
#include <AY2D/ParametricSpriteCodec2D.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <string_view>

namespace ayt::ay2d::editor {
namespace {
using Json = nlohmann::json;
constexpr std::size_t kMaximumDocumentBytes = 4 * 1024 * 1024;

void knownKeys(const Json& object,
               std::initializer_list<std::string_view> keys) {
    if (!object.is_object()) throw std::runtime_error("expected object");
    for (auto it = object.begin(); it != object.end(); ++it)
        if (std::find(keys.begin(), keys.end(), it.key()) == keys.end())
            throw std::runtime_error("unknown field: " + it.key());
}
float number(const Json& value) {
    if (!value.is_number()) throw std::runtime_error("expected number");
    return value.get<float>();
}
std::string name(const Json& value) {
    if (!value.is_string()) throw std::runtime_error("expected string");
    return value.get<std::string>();
}
std::vector<float> numbers(const Json& value, std::size_t count) {
    if (!value.is_array() || value.size() != count)
        throw std::runtime_error("invalid numeric vector");
    std::vector<float> result;
    result.reserve(count);
    for (const auto& component : value) result.push_back(number(component));
    return result;
}
bool relativeTexturePath(const std::string& path) {
    if (path.empty() || path.size() > 1024 || path[0] == '/' ||
        path[0] == '\\' || path.find(':') != std::string::npos ||
        path.find('\\') != std::string::npos) return false;
    std::size_t begin = 0;
    while (begin < path.size()) {
        const auto end = path.find('/', begin);
        const auto segment = path.substr(begin, end - begin);
        if (segment.empty() || segment == "." || segment == "..") return false;
        if (end == std::string::npos) break;
        begin = end + 1;
    }
    return path.back() != '/';
}
PuppetLayerDelta2D parseDelta(const Json& value) {
    knownKeys(value, {"x", "y", "rotation", "scaleX", "scaleY", "opacity"});
    PuppetLayerDelta2D delta;
    delta.x = number(value.at("x"));
    delta.y = number(value.at("y"));
    delta.rotation = number(value.at("rotation"));
    delta.scaleX = number(value.at("scaleX"));
    delta.scaleY = number(value.at("scaleY"));
    delta.opacity = number(value.at("opacity"));
    return delta;
}
Json encodeDelta(const PuppetLayerDelta2D& value) {
    return {{"x", value.x}, {"y", value.y},
        {"rotation", value.rotation}, {"scaleX", value.scaleX},
        {"scaleY", value.scaleY}, {"opacity", value.opacity}};
}
}

bool loadParametricSpriteDocument2D(const std::string& json,
                                    ParametricSpriteRig2D& rig,
                                    std::string& error) {
    try {
        if (json.size() > kMaximumDocumentBytes)
            throw std::runtime_error("document exceeds 4 MiB");
        const Json root = Json::parse(json);
        knownKeys(root, {"format", "version", "parameters", "layers", "presets"});
        if (name(root.at("format")) != "AliyatPuppet2D" ||
            !root.at("version").is_number_integer() ||
            (root.at("version").get<int>() != 1 &&
             root.at("version").get<int>() != 2 &&
             root.at("version").get<int>() != 3 &&
             root.at("version").get<int>() != 4 &&
             root.at("version").get<int>() != 5 &&
             root.at("version").get<int>() != 6))
            throw std::runtime_error("unsupported puppet format/version");
        const int version = root.at("version").get<int>();
        if (version < 4 && root.contains("presets"))
            throw std::runtime_error("presets require puppet version 4");
        const auto& parameterJson = root.at("parameters");
        const auto& layerJson = root.at("layers");
        if (!parameterJson.is_array() || !layerJson.is_array() ||
            parameterJson.size() > 64 || layerJson.size() > 256)
            throw std::runtime_error("invalid parameter/layer count");
        std::vector<PuppetParameter2D> parameters;
        std::vector<PuppetLayer2D> layers;
        parameters.reserve(parameterJson.size());
        layers.reserve(layerJson.size());
        for (const auto& item : parameterJson) {
            knownKeys(item, {"name", "minimum", "default", "maximum"});
            parameters.push_back({name(item.at("name")),
                number(item.at("minimum")), number(item.at("default")),
                number(item.at("maximum"))});
        }
        for (const auto& item : layerJson) {
            if (version == 1)
                knownKeys(item, {"name", "texture", "position", "rotation",
                    "scale", "opacity", "uv", "renderLayer", "bindings"});
            else if (version == 2)
                knownKeys(item, {"name", "texture", "position", "rotation",
                    "scale", "opacity", "uv", "renderLayer", "bindings",
                    "parent"});
            else if (version < 5)
                knownKeys(item, {"name", "texture", "position", "rotation",
                    "scale", "opacity", "uv", "renderLayer", "bindings",
                    "parent", "variants"});
            else if (version == 5)
                knownKeys(item, {"name", "texture", "position", "rotation",
                    "scale", "opacity", "uv", "renderLayer", "bindings",
                    "parent", "variants", "mesh"});
            else
                knownKeys(item, {"name", "texture", "position", "rotation",
                    "scale", "opacity", "uv", "renderLayer", "bindings",
                    "parent", "variants", "mesh", "maskTexture"});
            PuppetLayer2D layer;
            layer.name = name(item.at("name"));
            layer.texturePath = name(item.at("texture"));
            if (version >= 6 && item.contains("maskTexture")) {
                layer.maskTexturePath = name(item.at("maskTexture"));
                if (!relativeTexturePath(layer.maskTexturePath))
                    throw std::runtime_error("mask texture path is not project-relative");
            }
            if (version >= 2) layer.parentName = name(item.at("parent"));
            if (!relativeTexturePath(layer.texturePath))
                throw std::runtime_error("texture path is not project-relative");
            const auto position = numbers(item.at("position"), 2);
            const auto scale = numbers(item.at("scale"), 2);
            const auto uv = numbers(item.at("uv"), 4);
            layer.x = position[0]; layer.y = position[1];
            layer.rotation = number(item.at("rotation"));
            layer.scaleX = scale[0]; layer.scaleY = scale[1];
            layer.opacity = number(item.at("opacity"));
            layer.u0 = uv[0]; layer.v0 = uv[1];
            layer.u1 = uv[2]; layer.v1 = uv[3];
            const auto& renderLayer = item.at("renderLayer");
            if (!renderLayer.is_number_integer() ||
                renderLayer.get<int>() < 0 || renderLayer.get<int>() > 31)
                throw std::runtime_error("invalid render layer");
            layer.renderLayer = static_cast<std::uint8_t>(renderLayer.get<int>());
            const auto& bindings = item.at("bindings");
            if (!bindings.is_array() || bindings.size() > 32)
                throw std::runtime_error("invalid binding count");
            for (const auto& binding : bindings) {
                knownKeys(binding, {"parameter", "minimum", "maximum"});
                const auto parameterName = name(binding.at("parameter"));
                const auto found = std::find_if(parameters.begin(),
                    parameters.end(), [&](const auto& p) {
                        return p.name == parameterName;
                    });
                if (found == parameters.end())
                    throw std::runtime_error("unknown parameter binding");
                layer.bindings.push_back({
                    static_cast<std::uint16_t>(found - parameters.begin()),
                    parseDelta(binding.at("minimum")),
                    parseDelta(binding.at("maximum"))});
            }
            if (version >= 3) {
                const auto& variants = item.at("variants");
                if (!variants.is_array() || variants.size() > 8)
                    throw std::runtime_error("invalid variant count");
                for (const auto& variant : variants) {
                    knownKeys(variant, {"parameter", "threshold", "texture", "uv"});
                    const auto parameterName = name(variant.at("parameter"));
                    const auto found = std::find_if(parameters.begin(),
                        parameters.end(), [&](const auto& p) {
                            return p.name == parameterName;
                        });
                    if (found == parameters.end())
                        throw std::runtime_error("unknown variant parameter");
                    const auto texture = name(variant.at("texture"));
                    if (!relativeTexturePath(texture))
                        throw std::runtime_error("variant texture path is not project-relative");
                    const auto variantUv = numbers(variant.at("uv"), 4);
                    layer.variants.push_back({
                        static_cast<std::uint16_t>(found - parameters.begin()),
                        number(variant.at("threshold")), texture,
                        variantUv[0], variantUv[1], variantUv[2], variantUv[3]});
                }
            }
            if (version >= 5 && item.contains("mesh")) {
                const auto& geometry = item.at("mesh");
                knownKeys(geometry,{"vertices","indices","bindings"});
                const auto& vertices = geometry.at("vertices");
                const auto& indices = geometry.at("indices");
                const auto& deforms = geometry.at("bindings");
                if (!vertices.is_array() || vertices.size() < 3 ||
                    vertices.size() > 256 || !indices.is_array() ||
                    indices.empty() || indices.size() > 1536 ||
                    !deforms.is_array() || deforms.size() > 16)
                    throw std::runtime_error("invalid mesh size");
                PuppetLayerMesh2D mesh;
                for (const auto& vertex : vertices) {
                    const auto components = numbers(vertex,4);
                    mesh.vertices.push_back({components[0],components[1],
                                             components[2],components[3]});
                }
                for (const auto& index : indices) {
                    if (!index.is_number_integer() || index.get<int>() < 0 ||
                        index.get<int>() >= int(mesh.vertices.size()))
                        throw std::runtime_error("invalid mesh index");
                    mesh.indices.push_back(std::uint16_t(index.get<int>()));
                }
                for (const auto& deform : deforms) {
                    knownKeys(deform,{"parameter","minimum","maximum"});
                    const auto parameterName=name(deform.at("parameter"));
                    const auto found=std::find_if(parameters.begin(),
                        parameters.end(),[&](const auto& p) {
                            return p.name==parameterName;
                        });
                    if (found==parameters.end())
                        throw std::runtime_error("unknown mesh parameter");
                    const auto& minimum=deform.at("minimum");
                    const auto& maximum=deform.at("maximum");
                    if (!minimum.is_array() || !maximum.is_array() ||
                        minimum.size()!=mesh.vertices.size() ||
                        maximum.size()!=mesh.vertices.size())
                        throw std::runtime_error("invalid mesh displacement count");
                    PuppetMeshBinding2D binding;
                    binding.parameter=std::uint16_t(found-parameters.begin());
                    for (const auto& delta : minimum) {
                        const auto components=numbers(delta,2);
                        binding.atMinimum.push_back({components[0],components[1]});
                    }
                    for (const auto& delta : maximum) {
                        const auto components=numbers(delta,2);
                        binding.atMaximum.push_back({components[0],components[1]});
                    }
                    mesh.bindings.push_back(std::move(binding));
                }
                layer.mesh=std::move(mesh);
            }
            layers.push_back(std::move(layer));
        }
        std::vector<PuppetPreset2D> presets;
        if (version >= 4) {
            const auto& authored = root.at("presets");
            if (!authored.is_array() || authored.size() > 64)
                throw std::runtime_error("invalid preset count");
            for (const auto& item : authored) {
                knownKeys(item, {"name", "values"});
                PuppetPreset2D preset;
                preset.name = name(item.at("name"));
                const auto& values = item.at("values");
                if (!values.is_object() || values.empty() ||
                    values.size() > parameters.size())
                    throw std::runtime_error("invalid preset values");
                for (auto it = values.begin(); it != values.end(); ++it) {
                    const auto found = std::find_if(parameters.begin(),
                        parameters.end(), [&](const auto& p) {
                            return p.name == it.key();
                        });
                    if (found == parameters.end())
                        throw std::runtime_error("unknown preset parameter");
                    preset.values.push_back({
                        static_cast<std::uint16_t>(found - parameters.begin()),
                        number(it.value())});
                }
                presets.push_back(std::move(preset));
            }
        }
        if (!rig.load(std::move(parameters), std::move(layers),
                      std::move(presets)))
            throw std::runtime_error("invalid puppet rig");
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool saveParametricSpriteDocument2D(const ParametricSpriteRig2D& rig,
                                    std::string& json,
                                    std::string& error) {
    try {
        if (!rig.parameterCount() || !rig.layerCount())
            throw std::runtime_error("empty puppet rig");
        bool hasMesh=false,hasMask=false;
        for (std::size_t i=0;i<rig.layerCount();++i)
        {
            hasMesh |= rig.layer(i).mesh.has_value();
            hasMask |= !rig.layer(i).maskTexturePath.empty();
        }
        Json root = {{"format", "AliyatPuppet2D"},
                     {"version", hasMask ? 6 : (hasMesh ? 5 : 4)},
                     {"parameters", Json::array()}, {"layers", Json::array()},
                     {"presets", Json::array()}};
        for (std::size_t i = 0; i < rig.parameterCount(); ++i) {
            const auto& p = rig.parameter(i);
            root["parameters"].push_back({{"name", p.name},
                {"minimum", p.minimum}, {"default", p.defaultValue},
                {"maximum", p.maximum}});
        }
        for (std::size_t i = 0; i < rig.layerCount(); ++i) {
            const auto& layer = rig.layer(i);
            if (!relativeTexturePath(layer.texturePath))
                throw std::runtime_error("texture path is not project-relative");
            if (!layer.maskTexturePath.empty() &&
                !relativeTexturePath(layer.maskTexturePath))
                throw std::runtime_error("mask texture path is not project-relative");
            Json bindings = Json::array();
            for (const auto& binding : layer.bindings)
                bindings.push_back({
                    {"parameter", rig.parameter(binding.parameter).name},
                    {"minimum", encodeDelta(binding.atMinimum)},
                    {"maximum", encodeDelta(binding.atMaximum)}});
            Json variants = Json::array();
            for (const auto& variant : layer.variants) {
                if (!relativeTexturePath(variant.texturePath))
                    throw std::runtime_error("variant texture path is not project-relative");
                variants.push_back({
                    {"parameter", rig.parameter(variant.parameter).name},
                    {"threshold", variant.threshold},
                    {"texture", variant.texturePath},
                    {"uv", {variant.u0, variant.v0, variant.u1, variant.v1}}});
            }
            Json authoredLayer = {
                {"name", layer.name}, {"texture", layer.texturePath},
                {"position", {layer.x, layer.y}},
                {"rotation", layer.rotation},
                {"scale", {layer.scaleX, layer.scaleY}},
                {"opacity", layer.opacity},
                {"uv", {layer.u0, layer.v0, layer.u1, layer.v1}},
                {"renderLayer", layer.renderLayer},
                {"parent", layer.parentName},
                {"bindings", std::move(bindings)},
                {"variants", std::move(variants)}};
            if (!layer.maskTexturePath.empty())
                authoredLayer["maskTexture"] = layer.maskTexturePath;
            if (layer.mesh) {
                Json mesh={{"vertices",Json::array()},
                           {"indices",Json::array()},
                           {"bindings",Json::array()}};
                for (const auto& vertex : layer.mesh->vertices)
                    mesh["vertices"].push_back(
                        {vertex.x,vertex.y,vertex.u,vertex.v});
                for (const auto index : layer.mesh->indices)
                    mesh["indices"].push_back(index);
                for (const auto& binding : layer.mesh->bindings) {
                    Json minimum=Json::array(), maximum=Json::array();
                    for (const auto& delta : binding.atMinimum)
                        minimum.push_back({delta.x,delta.y});
                    for (const auto& delta : binding.atMaximum)
                        maximum.push_back({delta.x,delta.y});
                    mesh["bindings"].push_back({
                        {"parameter",rig.parameter(binding.parameter).name},
                        {"minimum",std::move(minimum)},
                        {"maximum",std::move(maximum)}});
                }
                authoredLayer["mesh"]=std::move(mesh);
            }
            root["layers"].push_back(std::move(authoredLayer));
        }
        for (std::size_t i = 0; i < rig.presetCount(); ++i) {
            const auto& preset = rig.preset(i);
            Json values = Json::object();
            for (const auto& value : preset.values)
                values[rig.parameter(value.parameter).name] = value.value;
            root["presets"].push_back({{"name", preset.name},
                                         {"values", std::move(values)}});
        }
        auto candidate = root.dump(2);
        if (candidate.size() > kMaximumDocumentBytes)
            throw std::runtime_error("document exceeds 4 MiB");
        json.swap(candidate);
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

} // namespace ayt::ay2d::editor

namespace ayt::ay2d {

bool decodeParametricSpriteDocument2D(std::string_view bytes,
                                      ParametricSpriteRig2D& rig,
                                      std::string& error) {
    if (bytes.size() > 4u * 1024u * 1024u) {
        error = "document exceeds 4 MiB";
        return false;
    }
    return editor::loadParametricSpriteDocument2D(std::string(bytes), rig,
                                                   error);
}

} // namespace ayt::ay2d

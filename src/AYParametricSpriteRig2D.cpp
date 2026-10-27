#include <AY2D/ParametricSpriteRig2D.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace ayt::ay2d {
namespace {
bool finiteDelta(const PuppetLayerDelta2D& d) noexcept {
    return std::isfinite(d.x) && std::isfinite(d.y) &&
        std::isfinite(d.rotation) && std::isfinite(d.scaleX) &&
        std::isfinite(d.scaleY) && std::isfinite(d.opacity) &&
        std::abs(d.x) <= 1.0e6f && std::abs(d.y) <= 1.0e6f &&
        std::abs(d.rotation) <= 1.0e6f &&
        std::abs(d.scaleX) <= 1.0e6f &&
        std::abs(d.scaleY) <= 1.0e6f &&
        std::abs(d.opacity) <= 1.0e6f;
}
bool validName(const std::string& name) noexcept {
    return !name.empty() && name.size() <= 128;
}
}

bool ParametricSpriteRig2D::load(std::vector<PuppetParameter2D> parameters,
                                  std::vector<PuppetLayer2D> layers,
                                  std::vector<PuppetPreset2D> presets) {
    if (parameters.empty() || parameters.size() > 64 ||
        layers.empty() || layers.size() > 256 || presets.size() > 64) return false;
    std::set<std::string> parameterNames, layerNames;
    for (const auto& p : parameters) {
        if (!validName(p.name) || !parameterNames.insert(p.name).second ||
            !std::isfinite(p.minimum) || !std::isfinite(p.defaultValue) ||
            !std::isfinite(p.maximum) || p.minimum >= p.maximum ||
            p.defaultValue < p.minimum || p.defaultValue > p.maximum)
            return false;
    }
    std::set<std::string> presetNames;
    for (const auto& preset : presets) {
        if (!validName(preset.name) || !presetNames.insert(preset.name).second ||
            preset.values.empty() || preset.values.size() > parameters.size()) return false;
        std::set<std::uint16_t> seen;
        for (const auto& value : preset.values) {
            if (value.parameter >= parameters.size() ||
                !seen.insert(value.parameter).second ||
                !std::isfinite(value.value) ||
                value.value < parameters[value.parameter].minimum ||
                value.value > parameters[value.parameter].maximum) return false;
        }
    }
    for (const auto& layer : layers) {
        if (!validName(layer.name) || !layerNames.insert(layer.name).second ||
            layer.texturePath.empty() || layer.texturePath.size() > 1024 ||
            layer.maskTexturePath.size() > 1024 ||
            layer.renderLayer > 31 || layer.bindings.size() > 32 ||
            layer.variants.size() > 8 ||
            !std::isfinite(layer.x) || !std::isfinite(layer.y) ||
            !std::isfinite(layer.rotation) || !std::isfinite(layer.scaleX) ||
            !std::isfinite(layer.scaleY) || !std::isfinite(layer.opacity) ||
            std::abs(layer.x) > 1.0e6f || std::abs(layer.y) > 1.0e6f ||
            std::abs(layer.rotation) > 1.0e6f ||
            layer.scaleX > 1.0e6f || layer.scaleY > 1.0e6f ||
            layer.scaleX <= 0 || layer.scaleY <= 0 ||
            layer.opacity < 0 || layer.opacity > 1 ||
            !std::isfinite(layer.u0) || !std::isfinite(layer.v0) ||
            !std::isfinite(layer.u1) || !std::isfinite(layer.v1) ||
            layer.u0 < 0 || layer.u1 > 1 || layer.u0 >= layer.u1 ||
            layer.v0 < 0 || layer.v1 > 1 || layer.v0 >= layer.v1)
            return false;
        std::set<std::uint16_t> bindingIds;
        double minimumScaleX = layer.scaleX;
        double minimumScaleY = layer.scaleY;
        for (const auto& binding : layer.bindings) {
            if (binding.parameter >= parameters.size() ||
                !bindingIds.insert(binding.parameter).second ||
                !finiteDelta(binding.atMinimum) ||
                !finiteDelta(binding.atMaximum)) return false;
            minimumScaleX += std::min({0.0f, binding.atMinimum.scaleX,
                                       binding.atMaximum.scaleX});
            minimumScaleY += std::min({0.0f, binding.atMinimum.scaleY,
                                       binding.atMaximum.scaleY});
        }
        if (minimumScaleX <= 0 || minimumScaleY <= 0) return false;
        for (const auto& variant : layer.variants) {
            if (variant.parameter >= parameters.size() ||
                !std::isfinite(variant.threshold) ||
                variant.threshold < parameters[variant.parameter].minimum ||
                variant.threshold > parameters[variant.parameter].maximum ||
                variant.texturePath.empty() || variant.texturePath.size() > 1024 ||
                !std::isfinite(variant.u0) || !std::isfinite(variant.v0) ||
                !std::isfinite(variant.u1) || !std::isfinite(variant.v1) ||
                variant.u0 < 0 || variant.u1 > 1 || variant.u0 >= variant.u1 ||
                variant.v0 < 0 || variant.v1 > 1 || variant.v0 >= variant.v1)
                return false;
        }
        if (layer.mesh) {
            const auto& mesh = *layer.mesh;
            if (mesh.vertices.size() < 3 || mesh.vertices.size() > 256 ||
                mesh.indices.empty() || mesh.indices.size() > 1536 ||
                mesh.indices.size() % 3 || mesh.bindings.size() > 16)
                return false;
            for (const auto& vertex : mesh.vertices)
                if (!std::isfinite(vertex.x) || !std::isfinite(vertex.y) ||
                    !std::isfinite(vertex.u) || !std::isfinite(vertex.v) ||
                    std::abs(vertex.x) > 1.0e6f ||
                    std::abs(vertex.y) > 1.0e6f ||
                    vertex.u < 0 || vertex.u > 1 ||
                    vertex.v < 0 || vertex.v > 1) return false;
            for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
                const auto a = mesh.indices[i], b = mesh.indices[i+1],
                           c = mesh.indices[i+2];
                if (a >= mesh.vertices.size() || b >= mesh.vertices.size() ||
                    c >= mesh.vertices.size() || a == b || a == c || b == c)
                    return false;
            }
            std::set<std::uint16_t> bound;
            for (const auto& binding : mesh.bindings) {
                if (binding.parameter >= parameters.size() ||
                    !bound.insert(binding.parameter).second ||
                    binding.atMinimum.size() != mesh.vertices.size() ||
                    binding.atMaximum.size() != mesh.vertices.size())
                    return false;
                const auto valid = [](const PuppetMeshDisplacement2D& delta) {
                    return std::isfinite(delta.x) && std::isfinite(delta.y) &&
                        std::abs(delta.x) <= 1.0e6f &&
                        std::abs(delta.y) <= 1.0e6f;
                };
                if (!std::all_of(binding.atMinimum.begin(),
                        binding.atMinimum.end(),valid) ||
                    !std::all_of(binding.atMaximum.begin(),
                        binding.atMaximum.end(),valid)) return false;
            }
        }
    }
    std::vector<std::int32_t> parents(layers.size(), -1);
    for (std::size_t i = 0; i < layers.size(); ++i) {
        if (layers[i].parentName.empty()) continue;
        const auto found = std::find_if(layers.begin(), layers.end(),
            [&](const auto& candidate) {
                return candidate.name == layers[i].parentName;
            });
        if (found == layers.end() || found == layers.begin() + i) return false;
        parents[i] = static_cast<std::int32_t>(found - layers.begin());
    }
    for (std::size_t i = 0; i < parents.size(); ++i) {
        auto cursor = static_cast<std::int32_t>(i);
        for (std::size_t depth = 0; cursor >= 0; ++depth) {
            if (depth >= parents.size()) return false;
            cursor = parents[static_cast<std::size_t>(cursor)];
        }
    }
    std::vector<float> values;
    values.reserve(parameters.size());
    for (const auto& p : parameters) values.push_back(p.defaultValue);
    std::vector<float> baseline = values;
    _parameters = std::move(parameters);
    _layers = std::move(layers);
    _presets = std::move(presets);
    _parentIndices = std::move(parents);
    _baselineValues = std::move(baseline);
    _values = std::move(values);
    return true;
}

bool ParametricSpriteRig2D::applyPreset(const std::string& name) {
    if (name.empty()) return false;
    return blendPresets("", name, 1.0f);
}

bool ParametricSpriteRig2D::blendPresets(const std::string& from,
                                         const std::string& to,
                                         float weight) {
    if (!std::isfinite(weight) || weight < 0.0f || weight > 1.0f ||
        _parameters.empty()) return false;
    const auto find = [&](const std::string& name) -> const PuppetPreset2D* {
        if (name.empty()) return nullptr;
        const auto found = std::find_if(_presets.begin(), _presets.end(),
            [&](const PuppetPreset2D& preset) { return preset.name == name; });
        return found == _presets.end() ? nullptr : &*found;
    };
    const auto* first = find(from);
    const auto* second = find(to);
    if ((!from.empty() && !first) || (!to.empty() && !second)) return false;
    std::vector<float> candidate;
    candidate.reserve(_parameters.size());
    for (const auto& parameter : _parameters)
        candidate.push_back(parameter.defaultValue);
    if (first) for (const auto& value : first->values)
        candidate[value.parameter] = value.value;
    if (second) {
        std::vector<float> target;
        target.reserve(_parameters.size());
        for (const auto& parameter : _parameters)
            target.push_back(parameter.defaultValue);
        for (const auto& value : second->values)
            target[value.parameter] = value.value;
        for (std::size_t i = 0; i < candidate.size(); ++i)
            candidate[i] = static_cast<float>(
                (1.0 - double(weight)) * double(candidate[i]) +
                double(weight) * double(target[i]));
    } else if (weight > 0.0f) {
        for (std::size_t i = 0; i < candidate.size(); ++i)
            candidate[i] = static_cast<float>(
                (1.0 - double(weight)) * double(candidate[i]) +
                double(weight) * double(_parameters[i].defaultValue));
    }
    std::vector<float> baseline = candidate;
    _baselineValues.swap(baseline);
    _values.swap(candidate);
    return true;
}

bool ParametricSpriteRig2D::setParameters(
    std::span<const PuppetParameterValue2D> values) {
    std::vector<float> candidate = _values;
    std::set<std::uint16_t> seen;
    for (const auto& change : values) {
        if (change.parameter >= candidate.size() ||
            !std::isfinite(change.value) ||
            !seen.insert(change.parameter).second) return false;
        const auto& parameter = _parameters[change.parameter];
        candidate[change.parameter] = std::clamp(change.value,
            parameter.minimum, parameter.maximum);
    }
    _values.swap(candidate);
    return true;
}

void ParametricSpriteRig2D::resetParameters() noexcept {
    for (std::size_t i = 0; i < _values.size(); ++i)
        _values[i] = _baselineValues[i] = _parameters[i].defaultValue;
}

bool ParametricSpriteRig2D::evaluate(
    std::vector<PuppetLayerPose2D>& out) const {
    if (_parameters.empty() || _layers.empty()) return false;
    std::vector<PuppetLayerPose2D> candidate;
    candidate.reserve(_layers.size());
    for (const auto& layer : _layers) {
        PuppetLayerPose2D pose{layer.x, layer.y, layer.rotation,
                               layer.scaleX, layer.scaleY, layer.opacity};
        for (const auto& binding : layer.bindings) {
            const auto& p = _parameters[binding.parameter];
            const float value = _values[binding.parameter];
            const bool positive = value >= p.defaultValue;
            // The endpoints are finite floats, but their difference need not
            // fit in float (e.g. -FLT_MAX to +FLT_MAX).
            const double distance = positive
                ? double(p.maximum) - double(p.defaultValue)
                : double(p.defaultValue) - double(p.minimum);
            const float factor = distance > 0.0
                ? static_cast<float>(std::abs(double(value) -
                      double(p.defaultValue)) / distance) : 0.0f;
            const auto& delta = positive ? binding.atMaximum : binding.atMinimum;
            pose.x += factor * delta.x;
            pose.y += factor * delta.y;
            pose.rotation += factor * delta.rotation;
            pose.scaleX += factor * delta.scaleX;
            pose.scaleY += factor * delta.scaleY;
            pose.opacity += factor * delta.opacity;
        }
        if (!std::isfinite(pose.x) || !std::isfinite(pose.y) ||
            !std::isfinite(pose.rotation) || !std::isfinite(pose.scaleX) ||
            !std::isfinite(pose.scaleY) || !std::isfinite(pose.opacity) ||
            pose.scaleX <= 0 || pose.scaleY <= 0) return false;
        pose.opacity = std::clamp(pose.opacity, 0.0f, 1.0f);
        for (std::size_t i = 0; i < layer.variants.size(); ++i) {
            const auto& variant = layer.variants[i];
            if (_values[variant.parameter] >= variant.threshold)
                pose.variantIndex = static_cast<std::int16_t>(i);
        }
        candidate.push_back(pose);
    }
    out.swap(candidate);
    return true;
}

bool ParametricSpriteRig2D::evaluateMesh(
    std::size_t layerIndex, std::vector<PuppetMeshVertex2D>& out) const {
    if (layerIndex >= _layers.size() || !_layers[layerIndex].mesh) return false;
    const auto& layer = _layers[layerIndex];
    const auto& mesh = *layer.mesh;
    float u0=layer.u0, v0=layer.v0, u1=layer.u1, v1=layer.v1;
    for (const auto& variant : layer.variants)
        if (_values[variant.parameter] >= variant.threshold) {
            u0=variant.u0; v0=variant.v0;
            u1=variant.u1; v1=variant.v1;
        }
    std::vector<PuppetMeshVertex2D> candidate;
    candidate.reserve(mesh.vertices.size());
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        const auto& base = mesh.vertices[i];
        double x=base.x, y=base.y;
        for (const auto& binding : mesh.bindings) {
            const auto& parameter = _parameters[binding.parameter];
            const auto value = _values[binding.parameter];
            const bool positive = value >= parameter.defaultValue;
            const double distance = positive
                ? double(parameter.maximum) - parameter.defaultValue
                : double(parameter.defaultValue) - parameter.minimum;
            const double factor = distance > 0.0
                ? std::abs(double(value) - parameter.defaultValue) / distance
                : 0.0;
            const auto& delta = positive ? binding.atMaximum[i] :
                                           binding.atMinimum[i];
            x += factor * delta.x;
            y += factor * delta.y;
        }
        const double u = double(u0) + double(base.u) * (double(u1) - u0);
        const double v = double(v0) + double(base.v) * (double(v1) - v0);
        if (!std::isfinite(x) || !std::isfinite(y) ||
            std::abs(x) > 1.0e7 || std::abs(y) > 1.0e7 ||
            !std::isfinite(u) || !std::isfinite(v)) return false;
        candidate.push_back({float(x),float(y),float(u),float(v)});
    }
    out.swap(candidate);
    return true;
}

} // namespace ayt::ay2d

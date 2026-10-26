#include <AY2D/TrackingParameterMap2D.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace ayt::ay2d {

bool TrackingParameterMap2D::configure(
    const ParametricSpriteRig2D& rig,
    std::vector<TrackingBinding2D> bindings,
    std::uint64_t timeoutNs) {
    if (!rig.parameterCount() || bindings.empty() || bindings.size() > 64 ||
        !timeoutNs) return false;
    std::set<std::string> sources;
    std::set<std::uint16_t> parameters;
    for (const auto& b : bindings) {
        if (b.source.empty() || b.source.size() > 128 ||
            !sources.insert(b.source).second ||
            b.parameter >= rig.parameterCount() ||
            !parameters.insert(b.parameter).second ||
            !std::isfinite(b.inputMinimum) ||
            !std::isfinite(b.inputMaximum) ||
            !std::isfinite(b.outputMinimum) ||
            !std::isfinite(b.outputMaximum) ||
            !std::isfinite(b.minimumConfidence) ||
            !std::isfinite(b.smoothingSeconds) ||
            std::abs(b.inputMinimum) > 1.0e6f ||
            std::abs(b.inputMaximum) > 1.0e6f ||
            b.inputMinimum >= b.inputMaximum ||
            b.minimumConfidence < 0 || b.minimumConfidence > 1 ||
            b.smoothingSeconds < 0 || b.smoothingSeconds > 10)
            return false;
        const auto& p = rig.parameter(b.parameter);
        if (b.outputMinimum < p.minimum || b.outputMinimum > p.maximum ||
            b.outputMaximum < p.minimum || b.outputMaximum > p.maximum)
            return false;
    }
    _bindings = std::move(bindings);
    _parameterCount = rig.parameterCount();
    _parameterNames.clear();
    _parameterNames.reserve(_parameterCount);
    for (std::size_t i = 0; i < _parameterCount; ++i)
        _parameterNames.push_back(rig.parameter(i).name);
    _lastAcceptedNs.assign(_bindings.size(), 0);
    _timeoutNs = timeoutNs;
    _lastTimestampNs = 0;
    return true;
}

bool TrackingParameterMap2D::ingest(const TrackingFrame2D& frame,
                                    ParametricSpriteRig2D& rig) {
    if (_bindings.empty() || rig.parameterCount() != _parameterCount ||
        !frame.timestampNs || frame.timestampNs <= _lastTimestampNs ||
        frame.channels.size() > 128) return false;
    for (std::size_t i = 0; i < _parameterCount; ++i)
        if (_parameterNames[i] != rig.parameter(i).name) return false;
    std::set<std::string> names;
    for (const auto& channel : frame.channels) {
        if (channel.name.empty() || channel.name.size() > 128 ||
            !names.insert(channel.name).second ||
            !std::isfinite(channel.value) ||
            !std::isfinite(channel.confidence) ||
            channel.confidence < 0 || channel.confidence > 1) return false;
    }
    std::vector<PuppetParameterValue2D> changes;
    changes.reserve(_bindings.size());
    auto nextAccepted = _lastAcceptedNs;
    for (std::size_t i = 0; i < _bindings.size(); ++i) {
        const auto& binding = _bindings[i];
        const auto sample = std::find_if(frame.channels.begin(),
            frame.channels.end(), [&](const auto& channel) {
                return channel.name == binding.source;
            });
        if (sample == frame.channels.end() ||
            sample->confidence < binding.minimumConfidence) continue;
        const float deltaSeconds = _lastAcceptedNs[i]
            ? static_cast<float>(frame.timestampNs - _lastAcceptedNs[i]) * 1.0e-9f
            : 0.0f;
        const float input = std::clamp(sample->value,
            binding.inputMinimum, binding.inputMaximum);
        const float unit = (input - binding.inputMinimum) /
            (binding.inputMaximum - binding.inputMinimum);
        const double target = double(binding.outputMinimum) + double(unit) *
            (double(binding.outputMaximum) - double(binding.outputMinimum));
        const float alpha = !_lastAcceptedNs[i] || binding.smoothingSeconds == 0
            ? 1.0f
            : 1.0f - std::exp(-deltaSeconds / binding.smoothingSeconds);
        const double current = rig.parameterValue(binding.parameter);
        changes.push_back({binding.parameter,
            static_cast<float>(current + double(alpha) *
                (target - current))});
        nextAccepted[i] = frame.timestampNs;
    }
    if (!rig.setParameters(changes)) return false;
    _lastAcceptedNs.swap(nextAccepted);
    _lastTimestampNs = frame.timestampNs;
    return true;
}

bool TrackingParameterMap2D::expire(std::uint64_t nowNs,
                                    ParametricSpriteRig2D& rig) {
    if (_bindings.empty() || rig.parameterCount() != _parameterCount ||
        !_lastTimestampNs || nowNs < _lastTimestampNs) return false;
    for (std::size_t i = 0; i < _parameterCount; ++i)
        if (_parameterNames[i] != rig.parameter(i).name) return false;
    std::vector<PuppetParameterValue2D> defaults;
    defaults.reserve(_bindings.size());
    auto nextAccepted = _lastAcceptedNs;
    for (std::size_t i = 0; i < _bindings.size(); ++i) {
        if (!_lastAcceptedNs[i] ||
            nowNs - _lastAcceptedNs[i] < _timeoutNs) continue;
        const auto& binding = _bindings[i];
        defaults.push_back({binding.parameter,
            rig.parameterBaselineValue(binding.parameter)});
        nextAccepted[i] = 0;
    }
    if (defaults.empty()) return false;
    if (!rig.setParameters(defaults)) return false;
    _lastAcceptedNs.swap(nextAccepted);
    return true;
}

} // namespace ayt::ay2d

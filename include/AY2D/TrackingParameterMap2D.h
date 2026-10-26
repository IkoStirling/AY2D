#pragma once

#include <AY2D/ParametricSpriteRig2D.h>

#include <cstdint>
#include <string>
#include <vector>

namespace ayt::ay2d {

/// Backend-neutral face, hand or body channel sample. A capture adapter owns
/// camera permission, landmark inference and channel naming outside AY2D.
struct TrackingChannel2D {
    std::string name;
    float value = 0.0f;
    float confidence = 1.0f;
};
struct TrackingFrame2D {
    std::uint64_t timestampNs = 0;
    std::vector<TrackingChannel2D> channels;
};
struct TrackingBinding2D {
    std::string source;
    std::uint16_t parameter = 0;
    float inputMinimum = 0.0f, inputMaximum = 1.0f;
    float outputMinimum = 0.0f, outputMaximum = 1.0f;
    float minimumConfidence = 0.5f;
    float smoothingSeconds = 0.0f;
};

/// Maps ordered capture frames to one rig's authored parameter ranges.
/// Owner-thread only. Missing or low-confidence channels retain their current
/// value; expire() returns tracked parameters to defaults after a gap.
class TrackingParameterMap2D {
public:
    bool configure(const ParametricSpriteRig2D& rig,
                   std::vector<TrackingBinding2D> bindings,
                   std::uint64_t timeoutNs);
    bool ingest(const TrackingFrame2D& frame, ParametricSpriteRig2D& rig);
    bool expire(std::uint64_t nowNs, ParametricSpriteRig2D& rig);
    void reset() noexcept { _lastTimestampNs = 0; }
    std::uint64_t lastTimestampNs() const noexcept { return _lastTimestampNs; }
private:
    std::vector<TrackingBinding2D> _bindings;
    std::vector<std::string> _parameterNames;
    std::size_t _parameterCount = 0;
    std::uint64_t _timeoutNs = 0;
    std::uint64_t _lastTimestampNs = 0;
};

} // namespace ayt::ay2d
